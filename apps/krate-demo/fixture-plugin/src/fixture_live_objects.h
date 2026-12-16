#pragma once
// Krate Demo fixture: live-object counters (specs/krate-demo-phase3 plan §3.3 row fixture_live_objects, FR-044). Each
// counted class holds a FixtureLiveToken member whose constructor increments its kind and whose destructor decrements
// it, so a test reads how many objects of each kind are alive. Frozen.

#include <cstdint>

namespace Krate::DemoFixture {

enum class FixtureLiveKind : std::uint8_t {
    Provider, Dispatcher, OverlayPopup, HighlightOverlay, TooltipView, Transport, EventBridge, Count
};

struct FixtureLiveObjects {
    [[nodiscard]] static int count(FixtureLiveKind kind) noexcept;
};

template <FixtureLiveKind K>
class FixtureLiveToken {
public:
    FixtureLiveToken() noexcept;
    FixtureLiveToken(const FixtureLiveToken& other) noexcept;
    FixtureLiveToken& operator=(const FixtureLiveToken& other) noexcept = default;   // the count does not change
    ~FixtureLiveToken();
};

// Defined in fixture_live_objects.cpp for every kind.
extern template class FixtureLiveToken<FixtureLiveKind::Provider>;
extern template class FixtureLiveToken<FixtureLiveKind::Dispatcher>;
extern template class FixtureLiveToken<FixtureLiveKind::OverlayPopup>;
extern template class FixtureLiveToken<FixtureLiveKind::HighlightOverlay>;
extern template class FixtureLiveToken<FixtureLiveKind::TooltipView>;
extern template class FixtureLiveToken<FixtureLiveKind::Transport>;
extern template class FixtureLiveToken<FixtureLiveKind::EventBridge>;

} // namespace Krate::DemoFixture
