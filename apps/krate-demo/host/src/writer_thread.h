// Krate Demo host: the writer thread (plan §3.10, PD8; FR-004). Every 1 ms (sync::sleepFor): HostLog::drainAudio,
// then ProcessLoop::serviceOnWriter (the AudioRing into the WAV, the stop's wav_closed step, the mirror-drain post).
// TestSeams::holdWriter holds it (SC-023). Thread role `writer`.
#pragma once

#include <atomic>
#include <thread>

namespace Krate::DemoHost {

class HostLog;
class ProcessLoop;

class WriterThread {
public:
    WriterThread(HostLog& log, ProcessLoop& loop);
    ~WriterThread();
    WriterThread(const WriterThread&) = delete;
    WriterThread& operator=(const WriterThread&) = delete;

    void start();       // creates the writer thread
    void requestStop(); // the loop leaves after one last drain
    void join();        // UI thread

private:
    friend struct HostTestAccess;

    void run(); // the writer thread's loop
    void serviceOnce();

    HostLog& log_;
    ProcessLoop& loop_;
    std::atomic<bool> stopRequested_{false};
    std::thread thread_;
};

} // namespace Krate::DemoHost
