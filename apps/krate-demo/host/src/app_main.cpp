// Krate Demo host: the process entry (plan §3.20, PD2; FR-001, FR-077; tasks T002 item 5, correction 5). The
// editorhost platform layer owns wWinMain (platform.cpp:148-160): it calls HostApp::init on the UI thread and runs the
// GetMessage loop until the QuitFn below posts WM_QUIT. This is the only host/src file that names IPlatform.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "host_app.h"
#include "pipe_transport.h"

#include "public.sdk/samples/vst-hosting/editorhost/source/platform/appinit.h"
#include "public.sdk/samples/vst-hosting/editorhost/source/platform/iplatform.h"

#include <memory>

// Common Controls v6 (user report 2026-12-14): VSTGUI's Win32Frame::showTooltip creates a TOOLTIPS_CLASS window and
// sends TTM_POPUP, which exists only in comctl32 v6, and initTooltip drops the tooltip when TTM_ADDTOOL fails
// (vstgui4/vstgui/lib/platform/win32/win32frame.cpp:237-270, :468-494). A process gets v6 only when its manifest
// names it, as every DAW's does; the spike's manifest held only trustInfo, so tooltips never showed in the spike while
// they did in a DAW. https://learn.microsoft.com/windows/win32/controls/cookbook-overview
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {

// Static init, before wWinMain: a plugin crash ends the process without a dialog (the spike's setting,
// apps/krate-demo/probes/host-spike/src/spike_app.cpp:188). Declared before gInit, so it runs first.
[[maybe_unused]] const UINT gPreviousErrorMode = ::SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

std::unique_ptr<Krate::DemoHost::LineTransport> makeStdTransport()
{
    return std::make_unique<Krate::DemoHost::PipeTransport>(::GetStdHandle(STD_INPUT_HANDLE),
                                                            ::GetStdHandle(STD_OUTPUT_HANDLE));
}

void quitPlatform()
{
    Steinberg::Vst::EditorHost::IPlatform::instance().quit();
}

} // namespace

// appinit.h:29-35: hands the application to the platform singleton before wWinMain runs.
static const Steinberg::Vst::EditorHost::AppInit gInit(std::make_unique<Krate::DemoHost::HostApp>(&makeStdTransport,
                                                                                               &quitPlatform));
