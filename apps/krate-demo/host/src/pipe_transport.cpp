// Krate Demo host: the production LineTransport (plan §3.6, PD9; FR-083, FR-087).
//
// PeekNamedPipe "always returns immediately ... even if there is no data in the pipe" and reports in lpTotalBytesAvail
// "the total number of bytes available to be read from the pipe"; it takes the read end of an anonymous pipe
// (https://learn.microsoft.com/en-us/windows/win32/api/namedpipeapi/nf-namedpipeapi-peeknamedpipe, updated 2024-02-22).
// ReadFile then asks for exactly those bytes, so it never waits. The same page notes it can block "on a synchronous
// handle in a multi-threaded application" when another thread is in I/O on the handle: the IPC thread is the only
// reader of stdin.
#include "pipe_transport.h"

#include "protocol.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace Krate::DemoHost {

PipeTransport::PipeTransport(HANDLE input, HANDLE output) : input_(input), output_(output) {}

bool PipeTransport::isPipe(HANDLE handle) noexcept
{
    return GetFileType(handle) == FILE_TYPE_PIPE;
}

LineTransport::Read PipeTransport::tryReadLine(std::string& out)
{
    for (;;) {
        const std::size_t newline = buffer_.find('\n', scanned_);
        if (newline != std::string::npos) {
            out.assign(buffer_, 0, newline);
            buffer_.erase(0, newline + 1);
            scanned_ = 0;
            return Read::Line;
        }
        scanned_ = buffer_.size();

        if (buffer_.size() > kMaxLineBytes) {
            // Over the 64 MiB line limit with no '\n' yet: hand the bytes over so parseRequestLine refuses them as a
            // framing error (plan §3.4) instead of the buffer growing without bound.
            out = std::move(buffer_);
            buffer_.clear();
            scanned_ = 0;
            return Read::Line;
        }

        DWORD available = 0;
        // ERROR_BROKEN_PIPE once the write end is closed and the pipe drained is end of file (FR-087); any other
        // failure leaves stdin as unreadable, so it ends the session the same way.
        if (PeekNamedPipe(input_, nullptr, 0, nullptr, &available, nullptr) == FALSE)
            return Read::Eof;
        if (available == 0)
            return Read::NoData;

        const std::size_t old = buffer_.size();
        buffer_.resize(old + available);
        DWORD got = 0;
        const BOOL ok = ReadFile(input_, buffer_.data() + old, available, &got, nullptr);
        buffer_.resize(old + got);
        if (ok == FALSE)
            return Read::Eof;
    }
}

bool PipeTransport::writeLine(std::string_view line)
{
    while (!line.empty()) {
        const auto chunk =
            static_cast<DWORD>(std::min<std::size_t>(line.size(), std::numeric_limits<DWORD>::max()));
        DWORD written = 0;
        if (WriteFile(output_, line.data(), chunk, &written, nullptr) == FALSE || written == 0)
            return false;
        line.remove_prefix(written);
    }
    return true;
}

} // namespace Krate::DemoHost
