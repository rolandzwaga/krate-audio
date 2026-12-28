// Krate Demo host: the UI mirror of applied parameter points (plan §3.14).
#include "mirror.h"

#include "host_clock.h"
#include "host_log.h"
#include "plugin_ui_calls.h"
#include "schedule.h"

#include <nlohmann/json.hpp>

#include <algorithm>

namespace Krate::DemoHost {

namespace {

// Attempts per slot per drain while the audio thread is writing it; a slot not read whole stays dirty.
constexpr int kSlotReadTries = 64;

} // namespace

Mirror::Mirror() = default;

Mirror::~Mirror() = default;

void Mirror::configure(std::uint32_t capacity, std::int32_t params)
{
    const std::int32_t count = std::max<std::int32_t>(params, 0);
    queue_ = std::make_unique<SpscRing<MirrorEntry>>(std::max<std::size_t>(capacity, 1));
    slots_ = std::make_unique<Slot[]>(static_cast<std::size_t>(count));
    params_ = count;
    overflows_.store(0, std::memory_order_relaxed);
    queuedCount_ = 0;
    poppedCount_ = 0;
    staleBelow_.assign(static_cast<std::size_t>(count), 0);
}

void Mirror::pushFromAudio(const MirrorEntry& entry) noexcept
{
    if (!queue_)
        return;
    if (queue_->tryPush(entry)) {
        ++queuedCount_;
        return;
    }
    overflows_.fetch_add(1, std::memory_order_relaxed);
    if (entry.dumpIndex < 0 || entry.dumpIndex >= params_)
        return; // no slot to coalesce into (impossible after validation); counted above
    Slot& slot = slots_[static_cast<std::size_t>(entry.dumpIndex)];
    const std::uint32_t seq = slot.seq.load(std::memory_order_relaxed);
    slot.seq.store(seq + 1u, std::memory_order_relaxed); // odd: a write is in progress
    std::atomic_thread_fence(std::memory_order_release);
    slot.sample.store(entry.sample, std::memory_order_relaxed);
    slot.block.store(entry.block, std::memory_order_relaxed);
    slot.id.store(entry.id, std::memory_order_relaxed);
    slot.value.store(entry.value, std::memory_order_relaxed);
    slot.uploadId.store(entry.uploadId, std::memory_order_relaxed);
    slot.transition.store(entry.transition, std::memory_order_relaxed);
    slot.queuedBefore.store(queuedCount_, std::memory_order_relaxed);
    slot.seq.store(seq + 2u, std::memory_order_release); // even: the fields are whole
}

bool Mirror::readSlot(Slot& slot, std::int32_t dumpIndex, MirrorEntry& out, std::uint64_t& queuedBefore) noexcept
{
    for (int attempt = 0; attempt < kSlotReadTries; ++attempt) {
        const std::uint32_t before = slot.seq.load(std::memory_order_acquire);
        if (before == slot.consumed.load(std::memory_order_relaxed))
            return false;
        if ((before & 1u) != 0u)
            continue;
        out.sample = slot.sample.load(std::memory_order_relaxed);
        out.block = slot.block.load(std::memory_order_relaxed);
        out.dumpIndex = dumpIndex;
        out.id = slot.id.load(std::memory_order_relaxed);
        out.value = slot.value.load(std::memory_order_relaxed);
        out.uploadId = slot.uploadId.load(std::memory_order_relaxed);
        out.transition = slot.transition.load(std::memory_order_relaxed);
        queuedBefore = slot.queuedBefore.load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (slot.seq.load(std::memory_order_relaxed) == before) {
            slot.consumed.store(before, std::memory_order_relaxed);
            return true;
        }
    }
    return false;
}

void Mirror::applyEntry(const MirrorEntry& entry, PluginUiCalls& ui, HostLog& log)
{
    const std::int64_t uiNs = steadyNowNs();
    const Steinberg::tresult result = ui.setParamNormalized(entry.id, entry.value);
    log.line("mirror", nlohmann::json{{"block", entry.block}, {"uiNs", uiNs}, {"tresult", result}});
}

std::uint32_t Mirror::drainOnUi(PluginUiCalls& ui, HostLog& log)
{
    // The transitions whose last entry was pushed before this point (acquire pairs with the audio thread's release).
    completedNow_.clear();
    for (std::size_t w = 0; w < watched_.size(); ++w) {
        const WatchedBatch& watched = watched_[w];
        for (std::size_t k = 0; k < watched.transitions.size(); ++k) {
            if (!watched.transitions[k].reported &&
                watched.batch->transitionApplied[k].load(std::memory_order_acquire) != 0)
                completedNow_.emplace_back(w, k);
        }
    }

    std::uint32_t applied = 0;
    if (queue_) {
        MirrorEntry entry{};
        while (queue_->tryPop(entry)) {
            const std::uint64_t popped = poppedCount_++;
            if (entry.dumpIndex >= 0 && entry.dumpIndex < params_ &&
                popped < staleBelow_[static_cast<std::size_t>(entry.dumpIndex)])
                continue; // a newer value of this parameter already reached the controller from its slot
            applyEntry(entry, ui, log);
            ++applied;
        }
        for (std::int32_t i = 0; i < params_; ++i) {
            const auto index = static_cast<std::size_t>(i);
            std::uint64_t queuedBefore = 0;
            if (!readSlot(slots_[index], i, entry, queuedBefore))
                continue;
            staleBelow_[index] = std::max(staleBelow_[index], queuedBefore);
            applyEntry(entry, ui, log);
            ++applied;
        }
    }

    if (!completedNow_.empty()) {
        const std::int64_t mirroredUiNs = steadyNowNs();
        for (const auto& [w, k] : completedNow_) {
            const ScheduleBatch& batch = *watched_[w].batch;
            WatchedTransition& transition = watched_[w].transitions[k];
            transition.reported = true;
            const std::int64_t requestedSamples = transition.lastScheduled - transition.firstScheduled;
            log.line("transition", nlohmann::json{{"uploadId", batch.uploadId},
                                                  {"transition", transition.transition},
                                                  {"entries", transition.entries},
                                                  {"requestedSamples", requestedSamples},
                                                  {"firstScheduled", transition.firstScheduled},
                                                  {"lastScheduled", transition.lastScheduled},
                                                  {"firstApplied", batch.firstAppliedSample[k]},
                                                  {"lastApplied", batch.lastAppliedSample[k]},
                                                  {"mirroredUiNs", mirroredUiNs}});
            completed_.emplace_back(batch.uploadId, transition.transition);
        }
    }
    return applied;
}

bool Mirror::hasWork() const noexcept
{
    if (queue_ && queue_->sizeApprox() > 0)
        return true;
    for (std::int32_t i = 0; i < params_; ++i) {
        const Slot& slot = slots_[static_cast<std::size_t>(i)];
        if (slot.seq.load(std::memory_order_acquire) != slot.consumed.load(std::memory_order_relaxed))
            return true;
    }
    return false;
}

std::uint64_t Mirror::overflows() const noexcept
{
    return overflows_.load(std::memory_order_relaxed);
}

void Mirror::watchBatch(const ScheduleBatch* batch)
{
    if (batch == nullptr)
        return;
    for (const WatchedBatch& watched : watched_) {
        if (watched.batch == batch)
            return;
    }
    WatchedBatch watched;
    watched.batch = batch;
    watched.transitions.reserve(batch->transitionIndices.size());
    for (const std::uint32_t index : batch->transitionIndices) {
        WatchedTransition transition;
        transition.transition = index;
        bool first = true;
        for (const ScheduleEntry& entry : batch->entries) { // sorted by sample
            if (entry.kind != ScheduleEntry::Kind::Param || entry.transition != index)
                continue;
            if (first)
                transition.firstScheduled = entry.sample;
            transition.lastScheduled = entry.sample;
            first = false;
            ++transition.entries;
        }
        watched.transitions.push_back(transition);
    }
    watched_.push_back(std::move(watched));
}

void Mirror::unwatchAll()
{
    watched_.clear();
    completedNow_.clear();
}

std::vector<std::pair<std::uint32_t, std::uint32_t>> Mirror::takeCompletedTransitions()
{
    return std::exchange(completed_, {});
}

} // namespace Krate::DemoHost
