// Krate Demo fixture: live-object counters (plan §3.3 row fixture_live_objects, FR-044). Working from T003: one
// std::atomic<int> per kind.

#include "fixture_live_objects.h"

#include <array>
#include <atomic>
#include <cstddef>

namespace Krate::DemoFixture {

namespace {

std::array<std::atomic<int>, static_cast<std::size_t>(FixtureLiveKind::Count)>& liveCounters() noexcept {
    static std::array<std::atomic<int>, static_cast<std::size_t>(FixtureLiveKind::Count)> counters{};
    return counters;
}

std::atomic<int>& liveCounter(FixtureLiveKind kind) noexcept {
    return liveCounters()[static_cast<std::size_t>(kind)];
}

} // namespace

int FixtureLiveObjects::count(FixtureLiveKind kind) noexcept {
    if (kind >= FixtureLiveKind::Count)
        return 0;
    return liveCounter(kind).load(std::memory_order_acquire);
}

template <FixtureLiveKind K>
FixtureLiveToken<K>::FixtureLiveToken() noexcept {
    liveCounter(K).fetch_add(1, std::memory_order_acq_rel);
}

template <FixtureLiveKind K>
FixtureLiveToken<K>::FixtureLiveToken(const FixtureLiveToken& /*other*/) noexcept {
    liveCounter(K).fetch_add(1, std::memory_order_acq_rel);
}

template <FixtureLiveKind K>
FixtureLiveToken<K>::~FixtureLiveToken() {
    liveCounter(K).fetch_sub(1, std::memory_order_acq_rel);
}

template class FixtureLiveToken<FixtureLiveKind::Provider>;
template class FixtureLiveToken<FixtureLiveKind::Dispatcher>;
template class FixtureLiveToken<FixtureLiveKind::OverlayPopup>;
template class FixtureLiveToken<FixtureLiveKind::HighlightOverlay>;
template class FixtureLiveToken<FixtureLiveKind::TooltipView>;
template class FixtureLiveToken<FixtureLiveKind::Transport>;
template class FixtureLiveToken<FixtureLiveKind::EventBridge>;

} // namespace Krate::DemoFixture
