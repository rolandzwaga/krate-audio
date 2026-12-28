// Krate Demo host: the production LineTransport over the standard handles (plan §3.6, PD9; FR-083, FR-087). The IPC
// thread polls the input with PeekNamedPipe and reads with ReadFile only the bytes available, so a read never blocks;
// ERROR_BROKEN_PIPE is end of file. Writes loop WriteFile until the whole line is written.
#pragma once

#include "rpc_server.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstddef>
#include <string>
#include <string_view>

namespace Krate::DemoHost {

class PipeTransport final : public LineTransport {
public:
    // Production: GetStdHandle(STD_INPUT_HANDLE), GetStdHandle(STD_OUTPUT_HANDLE). Tests: a CreatePipe pair.
    PipeTransport(HANDLE input, HANDLE output);

    // GetFileType(handle) == FILE_TYPE_PIPE. HostApp::checkStartup refuses a non-pipe stdin with exit 2 (PD9).
    [[nodiscard]] static bool isPipe(HANDLE handle) noexcept;

    Read tryReadLine(std::string& out) override;
    bool writeLine(std::string_view line) override;

private:
    HANDLE input_;
    HANDLE output_;
    std::string buffer_;      // bytes read but not yet returned as a line
    std::size_t scanned_ = 0; // leading bytes of buffer_ already searched and holding no '\n'
};

} // namespace Krate::DemoHost
