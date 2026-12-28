// Krate Demo host: the slate overlay (specs/krate-demo-phase9 plan PD1, §3.14; FR-031, FR-032). Thread: UI.
//
// PD1, as the Windows SDK 10.0.26100.0 headers declare it (um/dcomp.h, um/d3d11.h, um/dwmapi.h):
// - D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, ...) (d3d11.h:15081),
//   D3D_DRIVER_TYPE_WARP when that fails; DCompositionCreateDevice(IDXGIDevice*, REFIID, void**) (dcomp.h:67) on the
//   device's IDXGIDevice; IDCompositionDevice::CreateTargetForHwnd(hwnd, topmost TRUE, ...) (dcomp.h:266), CreateVisual
//   (:273), CreateSurface(w, h, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE, ...) (:278).
//   https://learn.microsoft.com/en-us/windows/win32/api/dcomp/nf-dcomp-idcompositiondevice-createtargetforhwnd
// - The pattern: IDCompositionSurface::BeginDraw(nullptr, __uuidof(ID3D11Texture2D), ..., &offset) (dcomp.h:1240), one
//   ID3D11DeviceContext::UpdateSubresource of the whole image at `offset` (d3d11.h:8080; D3D11_BOX :1333), EndDraw
//   (:1247). "The retrieved offset is not necessarily the same as the top-left corner"; the first update covers the
//   whole surface; it "takes effect only after the application calls EndDraw and then ... Commit".
//   https://learn.microsoft.com/en-us/windows/win32/api/dcomp/nf-dcomp-idcompositionsurface-begindraw
// - Show: IDCompositionVisual::SetContent(surface) (:486), IDCompositionTarget::SetRoot(visual) (:403), Commit (:253),
//   WaitForCommitCompletion (:257), DwmFlush (dwmapi.h:529; spec FR-032), then steadyNowNs(). Hide: SetRoot(nullptr)
//   ("If visual is NULL, the visual tree is empty") and the same four steps.
// The surface's offset is a position inside DirectComposition's own texture, never a screen position.

#include "slate_overlay.h"

#include "host_clock.h"
#include "slate_pattern.h"

#include <dwmapi.h>
#include <dxgi.h>

#include <algorithm>
#include <cstddef>
#include <span>
#include <utility>

namespace Krate::DemoHost {

namespace {

constexpr std::size_t kBytesPerPixel = 4; // BGRA

} // namespace

bool SlateOverlay::prepare(HWND window, std::uint32_t slateId, std::uint32_t token, std::int32_t width,
                           std::int32_t height)
{
    if (window == nullptr || width <= 0 || height <= 0)
        return failed(E_INVALIDARG);
    if (dcompDevice_ != nullptr && window_ != window)
        release(); // a new window (the editor reopened): new target
    if (dcompDevice_ == nullptr && !createDevices(window))
        return false;

    const auto pixelCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    pixels_.assign(pixelCount, 0u);
    if (!SlatePattern::renderBgra(token, width, height, std::span<std::uint32_t>(pixels_)))
        return failed(E_INVALIDARG); // below PD2's 128 x 80

    Microsoft::WRL::ComPtr<IDCompositionSurface> surface;
    HRESULT result = dcompDevice_->CreateSurface(static_cast<UINT>(width), static_cast<UINT>(height),
                                                 DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_IGNORE,
                                                 surface.GetAddressOf());
    if (FAILED(result))
        return failed(result);

    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    POINT offset{};
    result = surface->BeginDraw(nullptr, IID_PPV_ARGS(texture.GetAddressOf()), &offset);
    if (FAILED(result))
        return failed(result);
    const D3D11_BOX box{.left = static_cast<UINT>(offset.x),
                        .top = static_cast<UINT>(offset.y),
                        .front = 0,
                        .right = static_cast<UINT>(offset.x) + static_cast<UINT>(width),
                        .bottom = static_cast<UINT>(offset.y) + static_cast<UINT>(height),
                        .back = 1};
    d3dContext_->UpdateSubresource(texture.Get(), 0, &box, pixels_.data(),
                                   static_cast<UINT>(static_cast<std::size_t>(width) * kBytesPerPixel), 0);
    result = surface->EndDraw();
    if (FAILED(result))
        return failed(result);

    const auto existing = std::find_if(surfaces_.begin(), surfaces_.end(),
                                       [slateId](const SlateSurface& s) { return s.slateId == slateId; });
    if (existing != surfaces_.end())
        existing->surface = std::move(surface);
    else
        surfaces_.push_back(SlateSurface{.slateId = slateId, .surface = std::move(surface)});
    lastError_ = S_OK;
    return true;
}

std::optional<std::int64_t> SlateOverlay::show(std::uint32_t slateId)
{
    IDCompositionSurface* surface = surfaceOf(slateId);
    if (surface == nullptr || visual_ == nullptr || target_ == nullptr) {
        (void)failed(E_UNEXPECTED); // not prepared
        return std::nullopt;
    }
    HRESULT result = visual_->SetContent(surface);
    if (SUCCEEDED(result))
        result = target_->SetRoot(visual_.Get());
    if (FAILED(result)) {
        (void)failed(result);
        return std::nullopt;
    }
    shown_ = slateId;
    return commitAndStamp();
}

std::optional<std::int64_t> SlateOverlay::hide()
{
    if (target_ == nullptr || visual_ == nullptr) {
        (void)failed(E_UNEXPECTED);
        return std::nullopt;
    }
    HRESULT result = target_->SetRoot(nullptr);
    if (SUCCEEDED(result))
        result = visual_->SetContent(nullptr);
    if (shown_.has_value()) { // a shown slate is done: its surface goes
        const std::uint32_t id = *shown_;
        std::erase_if(surfaces_, [id](const SlateSurface& s) { return s.slateId == id; });
        shown_.reset();
    }
    if (FAILED(result)) {
        (void)failed(result);
        return std::nullopt;
    }
    return commitAndStamp();
}

void SlateOverlay::release() noexcept
{
    if (target_ != nullptr && dcompDevice_ != nullptr) {
        (void)target_->SetRoot(nullptr);
        (void)dcompDevice_->Commit();
    }
    shown_.reset();
    surfaces_.clear();
    visual_.Reset();
    target_.Reset();
    dcompDevice_.Reset();
    d3dContext_.Reset();
    d3dDevice_.Reset();
    std::vector<std::uint32_t>().swap(pixels_);
    window_ = nullptr;
}

HRESULT SlateOverlay::lastError() const
{
    return lastError_;
}

bool SlateOverlay::createDevices(HWND window)
{
    constexpr UINT kFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT; // DirectComposition surfaces are BGRA
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    HRESULT result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, kFlags, nullptr, 0,
                                       D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf());
    if (FAILED(result)) {
        device.Reset();
        context.Reset();
        result = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, kFlags, nullptr, 0, D3D11_SDK_VERSION,
                                   device.GetAddressOf(), nullptr, context.GetAddressOf());
    }
    if (FAILED(result))
        return failed(result);

    Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
    result = device.As(&dxgiDevice);
    if (FAILED(result))
        return failed(result);
    Microsoft::WRL::ComPtr<IDCompositionDevice> dcomp;
    result = DCompositionCreateDevice(dxgiDevice.Get(), IID_PPV_ARGS(dcomp.GetAddressOf()));
    if (FAILED(result))
        return failed(result);
    Microsoft::WRL::ComPtr<IDCompositionTarget> target;
    result = dcomp->CreateTargetForHwnd(window, TRUE, target.GetAddressOf()); // topmost (PD1)
    if (FAILED(result))
        return failed(result);
    Microsoft::WRL::ComPtr<IDCompositionVisual> visual;
    result = dcomp->CreateVisual(visual.GetAddressOf());
    if (FAILED(result))
        return failed(result);

    d3dDevice_ = std::move(device);
    d3dContext_ = std::move(context);
    dcompDevice_ = std::move(dcomp);
    target_ = std::move(target);
    visual_ = std::move(visual);
    window_ = window;
    return true;
}

std::optional<std::int64_t> SlateOverlay::commitAndStamp()
{
    HRESULT result = dcompDevice_->Commit();
    if (SUCCEEDED(result))
        result = dcompDevice_->WaitForCommitCompletion();
    if (SUCCEEDED(result))
        result = DwmFlush();
    if (FAILED(result)) {
        (void)failed(result);
        return std::nullopt;
    }
    lastError_ = S_OK;
    return steadyNowNs();
}

bool SlateOverlay::failed(HRESULT result) noexcept
{
    lastError_ = result;
    return false;
}

IDCompositionSurface* SlateOverlay::surfaceOf(std::uint32_t slateId) const noexcept
{
    const auto found = std::find_if(surfaces_.begin(), surfaces_.end(),
                                    [slateId](const SlateSurface& s) { return s.slateId == slateId; });
    return found != surfaces_.end() ? found->surface.Get() : nullptr;
}

} // namespace Krate::DemoHost
