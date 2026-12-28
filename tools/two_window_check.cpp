// two_window_check -- two real editor windows of one plugin instance (specs/krate-demo-phase27 FR-068, FR-069; plan 3.9).
//
//   two_window_check --tree <abs build tree> --bundle <abs .vst3> --param <id> --close first|second --captures <abs dir>
//   two_window_check --self-test
//
// One process is one run: it loads one bundle by path, opens two windows on one controller, changes one parameter and
// sees both windows redraw, closes one window, sees the other one still redraw, closes it and unloads the bundle.
// Exit 0: passed. 1: a check failed. 2: wrong usage or a refused path, nothing loaded. The last line of a run is
// "TWO WINDOWS PASS" or "TWO WINDOWS FAIL <reason>". A hang is ended by the caller
// (specs/krate-demo-phase27/evidence/lane-w27-windows.mjs), which also gives the parameter per plugin.
//
// A development tool for Windows, built only with VSTWORK_BUILD_TWO_WINDOW_CHECK=ON and never published. It simulates no
// input, opens no audio device and writes only the pictures of a failed check, into --captures.
// --self-test loads nothing and shows nothing.
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/samples/vst-hosting/editorhost/source/platform/win32/window.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"

#include <windows.h>

#include <ole2.h>
#include <shlobj.h>
#include <userenv.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

namespace EditorHost = Steinberg::Vst::EditorHost;
using Steinberg::IPlugView;
using Steinberg::IPtr;
using Steinberg::kResultOk;
using Steinberg::kResultTrue;
using Steinberg::tresult;
using Steinberg::TUID;
using Steinberg::ViewRect;
using Steinberg::Vst::IEditController;
using Steinberg::Vst::ParamID;

constexpr std::size_t kMinChangedPixels = 30;
constexpr double kValueA = 0.2;
constexpr double kValueB = 0.8;
constexpr std::chrono::milliseconds kSettle{400}; // from a change to the picture
constexpr std::chrono::milliseconds kBetween{200}; // between the two pictures of one value
constexpr int kSecondWindowOffset = 60;

// Wrong usage or a refused path: exit 2. Every other exception is a failed check: exit 1.
struct Refused : std::runtime_error {
    using std::runtime_error::runtime_error;
};

[[noreturn]] void fail(const std::string& what)
{
    throw std::runtime_error(what);
}

[[noreturn]] void failWin32(const std::string& step)
{
    const DWORD error = GetLastError(); // before anything else can change it
    fail(step + ": GetLastError " + std::to_string(error));
}

void require(tresult result, const std::string& step)
{
    if (result != kResultOk)
        fail(step + ": tresult " + std::to_string(result));
}

// Flushed line by line, so that a crash keeps what came before it.
void say(const std::string& line)
{
    (void)std::fputs((line + "\n").c_str(), stdout);
    (void)std::fflush(stdout);
}

std::string toUtf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

// ---- the path check ---------------------------------------------------------------------------------------------------

// `name` is what a message shows: a real path would name the user's folder.
struct SystemFolder {
    std::string name;
    std::filesystem::path path;
};

bool equalsIgnoreCase(std::wstring_view a, std::wstring_view b)
{
    return CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) ==
           CSTR_EQUAL;
}

// At a folder boundary: "...\VST3x" is not below "...\VST3".
bool isBelow(const std::filesystem::path& path, const std::filesystem::path& folder)
{
    const std::wstring_view inner = path.native();
    const std::wstring_view outer = folder.native();
    if (outer.empty() || inner.size() <= outer.size() || !equalsIgnoreCase(inner.substr(0, outer.size()), outer))
        return false;
    return outer.back() == L'\\' || inner[outer.size()] == L'\\'; // a drive root ends with its separator
}

// Why the program must not load `bundle` from `tree`; empty when it may. Pure: absolute, normalised paths with
// backslashes and no trailing one. The rules are those of apps/krate-demo/host/src/module_path_guard.cpp.
std::string pathRefusal(const std::filesystem::path& tree, const std::filesystem::path& bundle, bool treeHasCache,
                        std::span<const SystemFolder> systemFolders)
{
    for (const SystemFolder& folder : systemFolders) {
        const auto isIn = [&folder](const std::filesystem::path& path) {
            return equalsIgnoreCase(path.native(), folder.path.native()) || isBelow(path, folder.path);
        };
        if (isIn(tree))
            return "--tree is in the system VST3 folder " + folder.name;
        if (isIn(bundle))
            return "--bundle is in the system VST3 folder " + folder.name;
    }
    if (!treeHasCache)
        return "--tree holds no CMakeCache.txt";
    if (!isBelow(bundle, tree))
        return "--bundle is not below --tree";
    if (!equalsIgnoreCase(bundle.extension().native(), L".vst3"))
        return "--bundle is not named *.vst3";
    return {};
}

// Links resolved and without a trailing separator. A part that does not exist stays as it is.
std::filesystem::path canonical(const std::filesystem::path& path, const std::string& name)
{
    std::error_code error;
    const std::filesystem::path resolved = std::filesystem::weakly_canonical(path, error);
    if (error || resolved.empty())
        throw Refused(name + " cannot be resolved: " + error.message());
    return resolved.has_filename() ? resolved : resolved.parent_path();
}

std::filesystem::path knownFolder(const KNOWNFOLDERID& id, const std::string& name)
{
    PWSTR text = nullptr;
    const HRESULT result = SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &text);
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owner(text, &CoTaskMemFree);
    if (FAILED(result) || text == nullptr)
        throw Refused("the folder " + name + " cannot be found out: HRESULT " + std::to_string(result));
    return text;
}

// The profile of the user who runs the process, whatever USERPROFILE says: the lane redirects it, and
// SHGetKnownFolderPath follows that for the folders of the user (plan 3.9).
// https://learn.microsoft.com/en-us/windows/win32/api/userenv/nf-userenv-getuserprofiledirectoryw
std::filesystem::path realProfile()
{
    HANDLE token = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token) == FALSE)
        throw Refused("the user's profile cannot be found out: OpenProcessToken " + std::to_string(GetLastError()));
    const std::unique_ptr<void, decltype(&CloseHandle)> owner(token, &CloseHandle);
    std::array<wchar_t, 1024> text{};
    auto size = static_cast<DWORD>(text.size());
    if (GetUserProfileDirectoryW(token, text.data(), &size) == FALSE)
        throw Refused("the user's profile cannot be found out: GetUserProfileDirectoryW " +
                      std::to_string(GetLastError()));
    return text.data();
}

std::filesystem::path localAppData()
{
    std::array<wchar_t, 1024> text{};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", text.data(), static_cast<DWORD>(text.size()));
    if (length == 0 || length >= text.size())
        throw Refused("the folder %LOCALAPPDATA% cannot be found out");
    return text.data();
}

std::vector<SystemFolder> systemFolders()
{
    std::vector<SystemFolder> folders{
        {.name = R"(<profile>\AppData\Local\Programs\Common\VST3)",
         .path = realProfile() / "AppData/Local/Programs/Common/VST3"},
        {.name = R"(<Common Files>\VST3)",
         .path = knownFolder(FOLDERID_ProgramFilesCommon, "<Common Files>") / "VST3"},
        {.name = R"(<Common Files (x86)>\VST3)",
         .path = knownFolder(FOLDERID_ProgramFilesCommonX86, "<Common Files (x86)>") / "VST3"},
        {.name = R"(%LOCALAPPDATA%\Programs\Common\VST3)", .path = localAppData() / "Programs/Common/VST3"},
    };
    for (SystemFolder& folder : folders)
        folder.path = canonical(folder.path, folder.name);
    return folders;
}

// ---- pictures ---------------------------------------------------------------------------------------------------------

// One colour per pixel, 0x00RRGGBB, from the top left.
struct Picture {
    int width = 0;
    int height = 0;
    std::vector<std::uint32_t> pixels;
};

// Of one window: A1 and A2 at the first value, B at the other one, C back at the first.
using Pictures = std::array<Picture, 4>;
constexpr std::array<const char*, 4> kPictureNames{"A1", "A2", "B", "C"};

// A pixel counts when A1 = A2 = C and B differs. So an animated display does not count, and a frozen window has none.
// The pictures have the same size.
std::size_t changedPixels(const Pictures& pictures)
{
    const auto& [a1, a2, b, c] = pictures;
    std::size_t changed = 0;
    for (std::size_t i = 0; i < a1.pixels.size(); ++i) {
        const std::uint32_t before = a1.pixels[i];
        if (a2.pixels[i] == before && c.pixels[i] == before && b.pixels[i] != before)
            ++changed;
    }
    return changed;
}

// Why the four pictures do not show a redraw; empty when they do.
std::string redrawFailure(const Pictures& pictures)
{
    for (std::size_t i = 0; i < pictures.size(); ++i) {
        const Picture& picture = pictures.at(i);
        if (picture.width != pictures.front().width || picture.height != pictures.front().height)
            return "the window changed its size between the pictures";
        const auto& pixels = picture.pixels;
        if (std::adjacent_find(pixels.begin(), pixels.end(), std::not_equal_to<>{}) == pixels.end())
            return std::string("picture ") + kPictureNames.at(i) + " has one colour";
    }
    const std::size_t changed = changedPixels(pictures);
    if (changed < kMinChangedPixels)
        return "only " + std::to_string(changed) + " pixels changed, required are " + std::to_string(kMinChangedPixels);
    return {};
}

// The GDI objects of one picture, released on every path.
struct GdiCapture {
    explicit GdiCapture(HWND captured) : window(captured), windowDc(GetDC(captured)) {}
    GdiCapture(const GdiCapture&) = delete;
    GdiCapture& operator=(const GdiCapture&) = delete;
    ~GdiCapture()
    {
        if (previous != nullptr)
            SelectObject(memoryDc, previous);
        if (bitmap != nullptr)
            DeleteObject(bitmap);
        if (memoryDc != nullptr)
            DeleteDC(memoryDc);
        if (windowDc != nullptr)
            ReleaseDC(window, windowDc);
    }

    HWND window;
    HDC windowDc;
    HDC memoryDc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
};

// 32 bits per pixel, the first row on top.
BITMAPINFOHEADER bitmapHeader(int width, int height)
{
    BITMAPINFOHEADER header{};
    header.biSize = sizeof(BITMAPINFOHEADER);
    header.biWidth = width;
    header.biHeight = -height;
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biCompression = BI_RGB;
    return header;
}

// The client area. PW_RENDERFULLCONTENT also takes VSTGUI's DirectComposition child: measured, not documented
// (specs/krate-demo/probes/results.md, P1-16 B5). Cut down from apps/krate-demo/probes/host-spike/src/client_capture.cpp.
Picture capture(HWND window, const std::string& name)
{
    if (IsWindowVisible(window) == FALSE)
        fail(name + " is not on the screen any more: closed or hidden from outside");
    RECT client{};
    if (GetClientRect(window, &client) == FALSE)
        failWin32(name + ", GetClientRect");
    Picture picture{.width = client.right, .height = client.bottom, .pixels = {}};
    if (picture.width <= 0 || picture.height <= 0)
        fail(name + " has an empty client area");

    GdiCapture gdi(window);
    if (gdi.windowDc == nullptr)
        failWin32(name + ", GetDC");
    gdi.memoryDc = CreateCompatibleDC(gdi.windowDc);
    if (gdi.memoryDc == nullptr)
        failWin32(name + ", CreateCompatibleDC");
    BITMAPINFO info{};
    info.bmiHeader = bitmapHeader(picture.width, picture.height);
    void* bits = nullptr;
    gdi.bitmap = CreateDIBSection(gdi.windowDc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (gdi.bitmap == nullptr || bits == nullptr)
        failWin32(name + ", CreateDIBSection");
    gdi.previous = SelectObject(gdi.memoryDc, gdi.bitmap);
    if (PrintWindow(window, gdi.memoryDc, PW_CLIENTONLY | PW_RENDERFULLCONTENT) == FALSE)
        failWin32(name + ", PrintWindow");
    GdiFlush();

    const std::span<const std::uint32_t> source(
        static_cast<const std::uint32_t*>(bits),
        static_cast<std::size_t>(picture.width) * static_cast<std::size_t>(picture.height));
    picture.pixels.reserve(source.size());
    for (const std::uint32_t pixel : source)
        picture.pixels.push_back(pixel & 0x00FFFFFFu); // the fourth byte is no colour
    return picture;
}

void writeBitmap(const Picture& picture, const std::filesystem::path& file)
{
    const BITMAPINFOHEADER header = bitmapHeader(picture.width, picture.height);
    const std::size_t pixelBytes = picture.pixels.size() * sizeof(std::uint32_t);
    BITMAPFILEHEADER fileHeader{};
    fileHeader.bfType = 0x4D42; // "BM"
    fileHeader.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    fileHeader.bfSize = static_cast<DWORD>(fileHeader.bfOffBits + pixelBytes);

    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(&fileHeader), sizeof fileHeader);
    out.write(reinterpret_cast<const char*>(&header), sizeof header);
    out.write(reinterpret_cast<const char*>(picture.pixels.data()), static_cast<std::streamsize>(pixelBytes));
    if (!out)
        say("the picture " + toUtf8(file.filename()) + " could not be written");
}

// ---- the host side of the plug-in ---------------------------------------------------------------------------------------

// The FUnknown part of an object that this program owns: a plug-in's release() must not delete it.
template <typename Interface>
class OwnedHere : public Interface {
public:
    tresult PLUGIN_API queryInterface(const TUID iid, void** object) override
    {
        if (Steinberg::FUnknownPrivate::iidEqual(iid, Interface::iid) ||
            Steinberg::FUnknownPrivate::iidEqual(iid, Steinberg::FUnknown::iid)) {
            *object = static_cast<Interface*>(this);
            return kResultOk;
        }
        *object = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }

protected:
    ~OwnedHere() = default;
};

class ComponentHandler final : public OwnedHere<Steinberg::Vst::IComponentHandler> {
public:
    tresult PLUGIN_API beginEdit(ParamID /*id*/) override { return kResultOk; }
    tresult PLUGIN_API performEdit(ParamID /*id*/, Steinberg::Vst::ParamValue /*value*/) override { return kResultOk; }
    tresult PLUGIN_API endEdit(ParamID /*id*/) override { return kResultOk; }
    tresult PLUGIN_API restartComponent(Steinberg::int32 /*flags*/) override { return kResultOk; }
};

bool sameSize(const ViewRect& a, const ViewRect& b)
{
    return a.getWidth() == b.getWidth() && a.getHeight() == b.getHeight();
}

// One editor of the controller in a window of its own.
class EditorWindow final : public EditorHost::IWindowController, public OwnedHere<Steinberg::IPlugFrame> {
public:
    explicit EditorWindow(std::string name) : name_(std::move(name)) {}
    EditorWindow(const EditorWindow&) = delete;
    EditorWindow& operator=(const EditorWindow&) = delete;
    ~EditorWindow() noexcept override { (void)tearDown(); }

    void open(IEditController& controller, int offset)
    {
        const IPtr<IPlugView> view = Steinberg::owned(controller.createView(Steinberg::Vst::ViewType::kEditor));
        if (!view)
            fail(name_ + ", createView: no view");
        require(view->isPlatformTypeSupported(Steinberg::kPlatformTypeHWND), name_ + ", isPlatformTypeSupported");
        ViewRect size{};
        require(view->getSize(&size), name_ + ", getSize");

        // The window wants a shared_ptr to its controller; this object is owned by the run, so the pointer owns nothing.
        const EditorHost::WindowControllerPtr self(static_cast<EditorHost::IWindowController*>(this),
                                                   [](EditorHost::IWindowController*) noexcept {});
        window_ = std::static_pointer_cast<EditorHost::Window>(EditorHost::Window::make(
            "Two-window check: " + name_, {.width = size.getWidth(), .height = size.getHeight()},
            view->canResize() == kResultTrue, self, GetModuleHandleW(nullptr)));
        if (!window_)
            failWin32(name_ + ", CreateWindowEx");
        hwnd_ = static_cast<HWND>(window_->getNativePlatformWindow().ptr);

        view_ = view; // before attached(): VSTGUI calls resizeView inside it
        (void)view->setFrame(this);
        const tresult attached = view->attached(hwnd_, Steinberg::kPlatformTypeHWND);
        if (attached != kResultOk) {
            (void)view->setFrame(nullptr); // not attached, so removed() must not be called
            view_ = nullptr;
            require(attached, name_ + ", attached");
        }

        // A process that was started hidden has its first ShowWindow call replaced by that command: this one uses it up.
        (void)ShowWindow(hwnd_, SW_HIDE);
        window_->show();
        if (SetWindowPos(hwnd_, nullptr, offset, offset, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE) == FALSE)
            failWin32(name_ + ", SetWindowPos");
        require(view->getSize(&size), name_ + ", getSize when open");
        fitClientTo(size);
    }

    void close()
    {
        const std::string failure = tearDown();
        if (!failure.empty())
            fail(failure);
    }

    [[nodiscard]] const std::string& name() const { return name_; }
    [[nodiscard]] Picture picture() const { return capture(hwnd_, name_); }

    // IWindowController. A window that is closed from outside is hidden; the next picture reports it.
    void onShow(EditorHost::IWindow& /*window*/) override {}
    void onClose(EditorHost::IWindow& /*window*/) override {}
    void onResize(EditorHost::IWindow& /*window*/, EditorHost::Size newSize) override
    {
        ViewRect wanted{0, 0, newSize.width, newSize.height};
        ViewRect current{};
        if (view_ && view_->getSize(&current) == kResultTrue && !sameSize(current, wanted))
            (void)view_->onSize(&wanted);
    }
    void onContentScaleFactorChanged(EditorHost::IWindow& /*window*/, float /*factor*/) override {} // never forwarded
    EditorHost::Size constrainSize(EditorHost::IWindow& /*window*/, EditorHost::Size requested) override
    {
        return requested;
    }

    // IPlugFrame
    tresult PLUGIN_API resizeView(IPlugView* view, ViewRect* newSize) override
    {
        if (view == nullptr || newSize == nullptr || view != view_.get())
            return Steinberg::kInvalidArgument;
        if (resizing_)
            return Steinberg::kResultFalse;
        resizing_ = true;
        fitClientTo(*newSize); // WM_SIZE -> onResize -> onSize when the view's size differs
        resizing_ = false;
        ViewRect current{};
        if (view->getSize(&current) == kResultTrue && !sameSize(current, *newSize))
            (void)view->onSize(newSize);
        return kResultTrue;
    }

private:
    // Closes everything, whatever fails on the way; the first failure, or empty. IWindow::close() only hides the window:
    // closeImmediately() drops its reference to itself, and nothing in that file destroys the handle
    // (public.sdk/samples/vst-hosting/editorhost/source/platform/win32/window.cpp:227-234, 264-267).
    std::string tearDown()
    {
        std::string failure;
        if (view_) {
            const tresult removed = view_->removed();
            if (removed != kResultOk)
                failure = name_ + ", removed: tresult " + std::to_string(removed);
            (void)view_->setFrame(nullptr);
            view_ = nullptr;
        }
        if (window_) {
            window_->closeImmediately();
            window_.reset();
            if (DestroyWindow(std::exchange(hwnd_, nullptr)) == FALSE && failure.empty())
                failure = name_ + ", DestroyWindow: GetLastError " + std::to_string(GetLastError());
        }
        return failure;
    }

    void fitClientTo(const ViewRect& size)
    {
        RECT frame{.left = 0, .top = 0, .right = size.getWidth(), .bottom = size.getHeight()};
        const auto style = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_STYLE));
        const auto extendedStyle = static_cast<DWORD>(GetWindowLongPtrW(hwnd_, GWL_EXSTYLE));
        (void)AdjustWindowRectExForDpi(&frame, style, FALSE, extendedStyle, GetDpiForWindow(hwnd_));
        (void)SetWindowPos(hwnd_, nullptr, 0, 0, frame.right - frame.left, frame.bottom - frame.top,
                           SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    std::string name_;
    std::shared_ptr<EditorHost::Window> window_;
    HWND hwnd_ = nullptr;
    IPtr<IPlugView> view_; // set while attached
    bool resizing_ = false;
};

// ---- one run ----------------------------------------------------------------------------------------------------------

struct Options {
    std::filesystem::path tree;
    std::filesystem::path bundle;
    std::filesystem::path captures;
    ParamID param = 0;
    bool closeFirst = true;
};

// Runs the message loop for `duration`: the editors' timers and paints need it.
void pumpFor(std::chrono::milliseconds duration)
{
    const auto end = std::chrono::steady_clock::now() + duration;
    for (;;) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != FALSE) {
            if (message.message == WM_QUIT)
                fail("the message loop was told to quit");
            (void)TranslateMessage(&message);
            (void)DispatchMessageW(&message);
            if (std::chrono::steady_clock::now() >= end)
                return;
        }
        const auto left = std::chrono::ceil<std::chrono::milliseconds>(end - std::chrono::steady_clock::now());
        if (left.count() <= 0)
            return;
        (void)MsgWaitForMultipleObjectsEx(0, nullptr, static_cast<DWORD>(left.count()), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
}

// Reports the four pictures of one window. When they show no redraw it keeps them in `captures` and gives the reason.
std::string judge(const Pictures& pictures, const std::string& label, const std::filesystem::path& captures)
{
    const std::string failure = redrawFailure(pictures);
    if (failure.empty()) {
        say(label + ": redraws, " + std::to_string(changedPixels(pictures)) + " pixels changed");
        return {};
    }
    for (std::size_t i = 0; i < pictures.size(); ++i) {
        std::filesystem::path file = captures / label;
        file += " ";
        file += kPictureNames.at(i);
        file += ".bmp";
        writeBitmap(pictures.at(i), file);
    }
    std::string reason = label;
    reason += " does not redraw: ";
    reason += failure;
    say(reason);
    return reason;
}

// Changes the parameter as a host does it, there and back, and requires every window of `windows` to show it.
void checkRedraw(IEditController& controller, const Options& options, std::span<EditorWindow* const> windows,
                 const std::string& phase)
{
    std::vector<Pictures> pictures(windows.size());
    const auto change = [&](double value) {
        require(controller.setParamNormalized(options.param, value),
                "setParamNormalized(" + std::to_string(options.param) + ")");
        pumpFor(kSettle);
    };
    const auto take = [&](std::size_t which) {
        for (std::size_t i = 0; i < windows.size(); ++i)
            pictures[i].at(which) = windows[i]->picture();
    };
    change(kValueA);
    take(0);
    pumpFor(kBetween);
    take(1);
    change(kValueB);
    take(2);
    change(kValueA);
    take(3);

    std::string failures;
    for (std::size_t i = 0; i < windows.size(); ++i) {
        const std::string reason = judge(pictures[i], phase + ", " + windows[i]->name(), options.captures);
        if (!reason.empty() && !failures.empty())
            failures += "; ";
        failures += reason;
    }
    if (!failures.empty())
        fail(failures);
}

struct OleSession {
    OleSession()
    {
        const HRESULT result = OleInitialize(nullptr);
        if (FAILED(result))
            fail("OleInitialize: HRESULT " + std::to_string(result));
    }
    OleSession(const OleSession&) = delete;
    OleSession& operator=(const OleSession&) = delete;
    ~OleSession() { OleUninitialize(); }
};

void refuseWrongPaths(Options& options)
{
    options.tree = canonical(options.tree, "--tree");
    options.bundle = canonical(options.bundle, "--bundle");
    std::error_code error;
    const bool treeHasCache = std::filesystem::is_regular_file(options.tree / "CMakeCache.txt", error);
    const std::string refusal = pathRefusal(options.tree, options.bundle, treeHasCache, systemFolders());
    if (!refusal.empty())
        throw Refused(refusal);
}

// Declared in the order of ownership: the windows go first, the module last, on every path.
void run(const Options& options)
{
    const OleSession ole;
    (void)EditorHost::ShcoreLibrary::instance().setProcessDpiAwareness(); // per monitor
    std::error_code error;
    std::filesystem::create_directories(options.captures, error);
    if (error)
        fail("--captures cannot be made: " + error.message());

    Steinberg::Vst::HostApplication host;
    ComponentHandler handler;
    std::string reason;
    const VST3::Hosting::Module::Ptr module = VST3::Hosting::Module::create(toUtf8(options.bundle), reason);
    if (!module)
        fail("Module::create: " + reason);
    say("loaded " + toUtf8(options.bundle.filename()));

    const VST3::Hosting::PluginFactory& factory = module->getFactory();
    factory.setHostContext(&host);
    Steinberg::Vst::PluginContextFactory::instance().setPluginContext(&host);
    const auto classes = factory.classInfos();
    const auto effect = std::find_if(classes.begin(), classes.end(),
                                     [](const auto& info) { return info.category() == kVstAudioEffectClass; });
    if (effect == classes.end())
        fail("the bundle has no audio effect class");
    const IPtr<Steinberg::Vst::PlugProvider> provider =
        Steinberg::owned(new Steinberg::Vst::PlugProvider(factory, *effect));
    if (!provider->initialize())
        fail("PlugProvider::initialize");
    const IPtr<IEditController> controller = provider->getControllerPtr();
    if (!controller)
        fail("the plugin has no controller");
    require(controller->setComponentHandler(&handler), "setComponentHandler");

    EditorWindow first("first window");
    EditorWindow second("second window");
    first.open(*controller, 0);
    second.open(*controller, kSecondWindowOffset);
    say("two windows are open");
    checkRedraw(*controller, options, std::array{&first, &second}, "both open");

    EditorWindow& closes = options.closeFirst ? first : second;
    EditorWindow& remains = options.closeFirst ? second : first;
    closes.close();
    say(closes.name() + " is closed");
    checkRedraw(*controller, options, std::array{&remains}, closes.name() + " closed");
    remains.close();
    say(remains.name() + " is closed");
}

// ---- the self-test ----------------------------------------------------------------------------------------------------

// Four equal pictures of 10 x 10 pixels in two colours.
Pictures frozenWindow()
{
    Picture picture{.width = 10, .height = 10, .pixels = std::vector<std::uint32_t>(100, 0x202020u)};
    picture.pixels.back() = 0x404040u;
    return {picture, picture, picture, picture};
}

void paint(Picture& picture, std::size_t from, std::size_t count, std::uint32_t colour)
{
    std::fill_n(picture.pixels.begin() + static_cast<std::ptrdiff_t>(from), count, colour);
}

// The exit code. Every case is run, so that a red one does not hide the next.
int selfTest()
{
    int failed = 0;
    // `expected` is a part of the reason; empty: no reason.
    const auto expect = [&failed](const std::string& name, const std::string& reason, std::string_view expected) {
        const bool passed = expected.empty() ? reason.empty() : reason.find(expected) != std::string::npos;
        if (!passed)
            ++failed;
        say((passed ? "ok   " : "FAIL ") + name + (reason.empty() ? "" : ": " + reason));
    };

    expect("a frozen window", redrawFailure(frozenWindow()), "only 0 pixels");

    Pictures animated = frozenWindow();
    paint(animated[1], 0, 50, 0x111111u);
    paint(animated[2], 0, 50, 0x222222u);
    paint(animated[3], 0, 50, 0x333333u);
    expect("a window that is only animated", redrawFailure(animated), "only 0 pixels");

    Pictures noReturn = frozenWindow();
    paint(noReturn[2], 0, 50, 0xFF0000u);
    paint(noReturn[3], 0, 50, 0xFF0000u);
    expect("a change that does not come back", redrawFailure(noReturn), "only 0 pixels");

    Pictures tooFew = frozenWindow();
    paint(tooFew[2], 0, kMinChangedPixels - 1, 0xFF0000u);
    expect("29 changed pixels", redrawFailure(tooFew), "only 29 pixels");

    Pictures enough = frozenWindow();
    paint(enough[2], 0, kMinChangedPixels, 0xFF0000u);
    expect("30 changed pixels", redrawFailure(enough), "");

    for (std::size_t i = 0; i < kPictureNames.size(); ++i) {
        Pictures oneColour = enough;
        paint(oneColour.at(i), 0, 100, 0u);
        const std::string name = kPictureNames.at(i);
        expect("a picture of one colour, " + name, redrawFailure(oneColour), name + " has one colour");
    }

    Pictures resized = enough;
    resized[2].width = 20;
    resized[2].height = 5;
    expect("a window that changed its size", redrawFailure(resized), "size");

    Pictures besideAnimation = animated;
    paint(besideAnimation[2], 50, kMinChangedPixels, 0xFF0000u);
    expect("a changed control beside an animated area", redrawFailure(besideAnimation), "");

    const std::array folders{
        SystemFolder{.name = "<one>", .path = LR"(C:\Common Files\VST3)"},
        SystemFolder{.name = "<two>", .path = LR"(C:\Users\someone\VST3)"},
    };
    const auto refusal = [&folders](const wchar_t* tree, const wchar_t* bundle, bool treeHasCache = true) {
        return pathRefusal(tree, bundle, treeHasCache, folders);
    };
    expect("a bundle in the tree", refusal(LR"(F:\off)", LR"(F:\off\VST3\Release\A.vst3)"), "");
    expect("the same in other letters", refusal(LR"(F:\OFF)", LR"(f:\off\VST3\Release\A.VST3)"), "");
    expect("a bundle in a system folder", refusal(LR"(F:\off)", LR"(C:\Common Files\VST3\A.vst3)"),
           "--bundle is in the system VST3 folder <one>");
    expect("a bundle in the second system folder, in other letters",
           refusal(LR"(F:\off)", LR"(c:\users\SOMEONE\vst3\Krate\A.vst3)"), "--bundle is in the system VST3 folder <two>");
    expect("a tree that is a system folder", refusal(LR"(C:\Common Files\VST3)", LR"(C:\Common Files\VST3\A.vst3)"),
           "--tree is in the system VST3 folder <one>");
    expect("a system folder below the tree", refusal(LR"(C:\Common Files)", LR"(C:\Common Files\VST3\A.vst3)"),
           "--bundle is in the system VST3 folder <one>");
    expect("VST3x next to VST3", refusal(LR"(C:\Common Files\VST3x)", LR"(C:\Common Files\VST3x\A.vst3)"), "");
    expect("a tree without a CMakeCache.txt", refusal(LR"(F:\off)", LR"(F:\off\A.vst3)", false), "CMakeCache.txt");
    expect("a bundle beside the tree", refusal(LR"(F:\off)", LR"(F:\off-beside\A.vst3)"), "not below");
    expect("the tree as the bundle", refusal(LR"(F:\off.vst3)", LR"(F:\off.vst3)"), "not below");
    expect("a file that is no bundle", refusal(LR"(F:\off)", LR"(F:\off\A.dll)"), "*.vst3");

    say(failed == 0 ? "SELF-TEST PASS" : "SELF-TEST FAIL " + std::to_string(failed) + " wrong");
    return failed == 0 ? 0 : 1;
}

// ---- the command line -------------------------------------------------------------------------------------------------

[[noreturn]] void refuseUsage(const std::string& reason)
{
    throw Refused(reason + "; usage: two_window_check --tree <abs build tree> --bundle <abs .vst3> --param <id> "
                           "--close first|second --captures <abs dir>, or --self-test");
}

// Each option once, in any order.
Options parse(std::span<const std::filesystem::path> args)
{
    constexpr std::array<std::string_view, 5> kNames{"--tree", "--bundle", "--param", "--close", "--captures"};
    std::array<std::filesystem::path, kNames.size()> values;
    if (args.size() % 2 != 0)
        refuseUsage("an option without a value");
    for (std::size_t i = 0; i < args.size(); i += 2) {
        const std::string option = toUtf8(args[i]);
        const auto found = std::find(kNames.begin(), kNames.end(), option);
        if (found == kNames.end())
            refuseUsage("unknown option \"" + option + "\"");
        std::filesystem::path& value = values.at(static_cast<std::size_t>(found - kNames.begin()));
        if (!value.empty())
            refuseUsage(option + " is given twice");
        value = args[i + 1];
    }
    for (std::size_t i = 0; i < kNames.size(); ++i)
        if (values.at(i).empty())
            refuseUsage(std::string(kNames.at(i)) + " is missing");

    Options options{.tree = values[0], .bundle = values[1], .captures = values[4]};
    if (!options.tree.is_absolute() || !options.bundle.is_absolute() || !options.captures.is_absolute())
        refuseUsage("--tree, --bundle and --captures are absolute paths");
    const std::string param = toUtf8(values[2]);
    const char* const end = param.data() + param.size();
    if (const auto [stop, error] = std::from_chars(param.data(), end, options.param); error != std::errc{} || stop != end)
        refuseUsage("--param is a parameter id");
    const std::string close = toUtf8(values[3]);
    if (close != "first" && close != "second")
        refuseUsage("--close is first or second");
    options.closeFirst = close == "first";
    return options;
}

// The last line, whatever line breaks the reason has.
int finish(int exitCode, std::string reason)
{
    std::replace_if(reason.begin(), reason.end(), [](char c) { return c == '\n' || c == '\r'; }, ' ');
    say("TWO WINDOWS FAIL " + reason);
    return exitCode;
}

} // namespace

// NOLINTNEXTLINE(misc-use-internal-linkage): the C runtime calls it
int wmain(int argc, wchar_t** argv)
{
    (void)SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX); // a crash shows no dialog
    try {
        const std::vector<std::filesystem::path> args(argv + 1, argv + argc);
        if (args.size() == 1 && args.front() == "--self-test")
            return selfTest();
        Options options = parse(args);
        refuseWrongPaths(options);
        run(options);
        say("TWO WINDOWS PASS");
        return 0;
    } catch (const Refused& refused) {
        return finish(2, refused.what());
    } catch (const std::exception& failure) {
        return finish(1, failure.what());
    }
}
