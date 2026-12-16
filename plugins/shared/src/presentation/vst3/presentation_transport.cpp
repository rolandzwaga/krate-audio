// Presentation API VST3 transport: the IIDs of its two interfaces (pluginterfaces/base/funknown.h:77, DEF_CLASS_IID).

#include "presentation/vst3/presentation_transport.h"

#include <cstddef>

namespace Krate::Plugins::Presentation {

namespace {

// True when the TUID DECLARE_CLASS_IID stored equals INLINE_UID over the PD4 longs (funknown.h:36-59, either order).
constexpr bool tuidMatchesLongs(const Steinberg::TUID& tuid, const std::array<std::uint32_t, 4>& l) noexcept {
    const Steinberg::TUID expected = INLINE_UID(l[0], l[1], l[2], l[3]);
    for (std::size_t i = 0; i < sizeof(Steinberg::TUID); ++i) {
        if (tuid[i] != expected[i])
            return false;
    }
    return true;
}

} // namespace

static_assert(tuidMatchesLongs(INLINE_UID_OF(IPresentationTransport), presentationIidLongs()),
              "IPresentationTransport's DECLARE_CLASS_IID literals are not kPresentationInterfaceUuid's PD4 longs");
static_assert(tuidMatchesLongs(INLINE_UID_OF(IPresentationEventReceiver), presentationReceiverIidLongs()),
              "IPresentationEventReceiver's DECLARE_CLASS_IID literals are not kPresentationEventReceiverUuid's PD4 longs");

DEF_CLASS_IID(IPresentationEventReceiver)
DEF_CLASS_IID(IPresentationTransport)

} // namespace Krate::Plugins::Presentation
