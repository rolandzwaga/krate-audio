// Krate Demo host: the writer thread (plan §3.10).
#include "writer_thread.h"

#include "host_log.h"
#include "host_sync.h"
#include "process_loop.h"
#include "test_seams.h"

#include <chrono>

namespace Krate::DemoHost {

WriterThread::WriterThread(HostLog& log, ProcessLoop& loop) : log_(log), loop_(loop) {}

WriterThread::~WriterThread()
{
    requestStop();
    sync::joinThread(thread_);
}

void WriterThread::start()
{
    if (thread_.joinable())
        return;
    stopRequested_.store(false, std::memory_order_release);
    thread_ = std::thread([this] { run(); });
}

void WriterThread::requestStop()
{
    stopRequested_.store(true, std::memory_order_release);
}

void WriterThread::join()
{
    sync::joinThread(thread_);
}

void WriterThread::serviceOnce()
{
    loop_.reportHandlerCallsOnAudio(log_.drainAudio()); // each one host.error (plan §3.17)
    loop_.serviceOnWriter(); // the AudioRing into the WAV, the stop's wav_closed step, the mirror-drain post (PD8)
}

void WriterThread::run()
{
    sync::setThisThreadRole(sync::ThreadRole::Writer, L"krate-demo-host writer");
    while (!stopRequested_.load(std::memory_order_acquire)) {
        // SC-023: while the test seam holds the writer, nothing is drained, so the rings fill.
        if (!testSeams().holdWriter.load(std::memory_order_acquire))
            serviceOnce();
        sync::sleepFor(std::chrono::milliseconds{1});
    }
    serviceOnce(); // the last drain after the stop request
}

} // namespace Krate::DemoHost
