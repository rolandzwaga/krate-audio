// Krate Demo host: the slate overlay (specs/krate-demo-phase9 plan PD1, §3.14; FR-031, FR-032). Thread: UI.
// One D3D11 device, one DirectComposition device, one topmost target on the editor's top-level window, one visual and
// one surface per prepared slate. show / hide commit, wait for the commit, DwmFlush, and return the steady-clock stamp
// in ns; empty on a failed call, whose HRESULT lastError() keeps. No screen position is read, stored or reported.
//
// The topmost target is the window's fourth layer, above the contents of every child window and above a non-topmost
// DirectComposition tree (IDCompositionDevice::CreateTargetForHwnd, PD1). The visual sits at (0, 0) of the target
// (risk R1: lane C9's first hidden case decides whether that is the client area's corner). It takes no focus and no
// input: a visual is not a window.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <d3d11.h>
#include <dcomp.h>
#include <wrl/client.h>

#include <cstdint>
#include <optional>
#include <vector>

namespace Krate::DemoHost {

class SlateOverlay {
public:
    // Renders the token's pattern (slate_pattern.h) at width x height into the surface of `slateId`, creating the
    // devices, the target and the visual on first use for `window`.
    bool prepare(HWND window, std::uint32_t slateId, std::uint32_t token, std::int32_t width, std::int32_t height);
    std::optional<std::int64_t> show(std::uint32_t slateId); // the drawn stamp (steady ns)
    std::optional<std::int64_t> hide();                      // the removed stamp (steady ns)
    void release() noexcept; // target, visual, surfaces and devices, before the window is destroyed
    [[nodiscard]] HRESULT lastError() const;

private:
    struct SlateSurface {
        std::uint32_t slateId = 0;
        Microsoft::WRL::ComPtr<IDCompositionSurface> surface;
    };

    bool createDevices(HWND window);                   // PD1: D3D11 (hardware, WARP fallback), DComp, target, visual
    std::optional<std::int64_t> commitAndStamp();       // Commit, WaitForCommitCompletion, DwmFlush, steadyNowNs
    bool failed(HRESULT result) noexcept;               // keeps the HRESULT; always false
    [[nodiscard]] IDCompositionSurface* surfaceOf(std::uint32_t slateId) const noexcept;

    HWND window_ = nullptr; // the target's window (a handle, never a position)
    Microsoft::WRL::ComPtr<ID3D11Device> d3dDevice_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> d3dContext_;
    Microsoft::WRL::ComPtr<IDCompositionDevice> dcompDevice_;
    Microsoft::WRL::ComPtr<IDCompositionTarget> target_;
    Microsoft::WRL::ComPtr<IDCompositionVisual> visual_;
    std::vector<SlateSurface> surfaces_;
    std::optional<std::uint32_t> shown_; // the slate whose surface is the visual's content while the root is set
    std::vector<std::uint32_t> pixels_;  // the CPU-built BGRA image, reused across prepares
    HRESULT lastError_ = S_OK;
};

} // namespace Krate::DemoHost
