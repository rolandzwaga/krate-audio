#if defined(_WIN32)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
// winsock2.h before windows.h (and before any header that may pull windows.h in).
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "rpc_channels.h"
#include "spike_app.h" // ExitCode

#include <fcntl.h>
#include <io.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>

// Plan §3.2.8 (FR-060, FR-061). Docs:
// - SetStdHandle: https://learn.microsoft.com/en-us/windows/console/setstdhandle
// - _dup / _dup2: https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/dup-dup2
// - _open_osfhandle (the descriptor owns the handle; _close closes it):
//   https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/open-osfhandle
// - WSAStartup (must precede every other Winsock call; nothing in the SDK or VSTGUI calls it, plan §1.1):
//   https://learn.microsoft.com/en-us/windows/win32/api/winsock/nf-winsock-wsastartup
// - TCP_NODELAY "Enables or disables the Nagle algorithm for TCP sockets ... disabled (set to FALSE) by default":
//   https://learn.microsoft.com/en-us/windows/win32/winsock/ipproto-tcp-socket-options
// The UCRT calls SetStdHandle from _dup2 only in a console application (Windows SDK 10.0.26100.0 source,
// ucrt/lowio/osfinfo.cpp:199-206); the spike is a GUI-subsystem program (wWinMain), so the guard calls it itself.

namespace KrateDemo::Probe {

namespace {

// Moves one complete line (without its "\n" or "\r\n") from buffer to out. false: no complete line buffered yet.
bool takeLine(std::string& buffer, std::string& out)
{
    const std::size_t newline = buffer.find('\n');
    if (newline == std::string::npos)
        return false;
    out.assign(buffer, 0, newline);
    buffer.erase(0, newline + 1);
    if (!out.empty() && out.back() == '\r')
        out.pop_back();
    return true;
}

std::string framed(std::string_view line)
{
    std::string bytes;
    bytes.reserve(line.size() + 1);
    bytes.append(line);
    bytes.push_back('\n');
    return bytes;
}

// Points CRT descriptor 1 and STD_OUTPUT_HANDLE at `file` (taking ownership of it). Throws on failure.
void redirectStdoutTo(HANDLE file)
{
    std::fflush(stdout);
    const int fd = _open_osfhandle(reinterpret_cast<intptr_t>(file), _O_WRONLY | _O_BINARY);
    if (fd == -1) {
        CloseHandle(file);
        throw std::runtime_error("StdoutGuard: _open_osfhandle failed");
    }
    if (_dup2(fd, 1) != 0) {
        _close(fd);
        throw std::runtime_error("StdoutGuard: _dup2 onto descriptor 1 failed");
    }
    _close(fd); // descriptor 1 holds its own duplicate of the handle
    SetStdHandle(STD_OUTPUT_HANDLE, reinterpret_cast<HANDLE>(_get_osfhandle(1)));
}

constexpr DWORD kShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// StdoutGuard

StdoutGuard::StdoutGuard(bool on, const std::filesystem::path& strayFile) : on_(on), strayFile_(strayFile)
{
    const HANDLE stdOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (stdOut == nullptr || stdOut == INVALID_HANDLE_VALUE)
        throw std::runtime_error("StdoutGuard: the process has no stdout handle");

    HANDLE protocol = nullptr;
    if (DuplicateHandle(GetCurrentProcess(), stdOut, GetCurrentProcess(), &protocol, 0, FALSE,
                        DUPLICATE_SAME_ACCESS) == 0)
        throw std::runtime_error("StdoutGuard: DuplicateHandle(stdout) failed, error " +
                                 std::to_string(GetLastError()));
    protocolHandle_ = protocol;

    if (!on_)
        return; // FR-061 measurement run: stdout is left alone, and the client counts the stray bytes itself

    // FILE_SHARE_DELETE: the stray file lives in the probe root, which the spike deletes at stop (PD10) while
    // descriptor 1 still holds it.
    const HANDLE stray = CreateFileW(strayFile_.c_str(), GENERIC_WRITE, kShareAll, nullptr, CREATE_ALWAYS,
                                     FILE_ATTRIBUTE_NORMAL, nullptr);
    if (stray == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        CloseHandle(protocol);
        protocolHandle_ = nullptr;
        throw std::runtime_error("StdoutGuard: cannot create the stray-stdout file, error " + std::to_string(error));
    }
    try {
        redirectStdoutTo(stray);
    } catch (...) {
        CloseHandle(protocol);
        protocolHandle_ = nullptr;
        throw;
    }
}

StdoutGuard::~StdoutGuard()
{
    if (on_) {
        // Release the stray file (so the probe root can go) without ever pointing stdout back at the protocol pipe.
        const HANDLE nul = CreateFileW(L"NUL", GENERIC_WRITE, kShareAll, nullptr, OPEN_EXISTING, 0, nullptr);
        if (nul != INVALID_HANDLE_VALUE) {
            try {
                redirectStdoutTo(nul);
            } catch (...) { // NOLINT(bugprone-empty-catch): a destructor must not throw; stdout then keeps the file
            }
        }
    }
    if (protocolHandle_ != nullptr)
        CloseHandle(static_cast<HANDLE>(protocolHandle_));
}

void* StdoutGuard::protocolHandle() const noexcept
{
    return protocolHandle_;
}

uint64_t StdoutGuard::divertedBytes() const
{
    if (!on_)
        return 0;
    std::fflush(stdout);
    // A fresh handle reads the stream's current size; the directory entry's size can lag while another handle writes.
    const HANDLE file =
        CreateFileW(strayFile_.c_str(), FILE_READ_ATTRIBUTES, kShareAll, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return 0;
    LARGE_INTEGER size{};
    const BOOL ok = GetFileSizeEx(file, &size);
    CloseHandle(file);
    return ok != 0 ? static_cast<uint64_t>(size.QuadPart) : 0;
}

// ---------------------------------------------------------------------------------------------------------------------
// StdioChannel

StdioChannel::StdioChannel(void* protocolHandle)
    : input_(GetStdHandle(STD_INPUT_HANDLE)), output_(protocolHandle)
{
}

bool StdioChannel::readLine(std::string& out)
{
    char buffer[16384];
    while (!takeLine(pending_, out)) {
        DWORD read = 0;
        if (ReadFile(static_cast<HANDLE>(input_), buffer, sizeof(buffer), &read, nullptr) == 0 || read == 0)
            return false; // EOF or broken pipe: the channel is closed (an unterminated fragment is dropped)
        pending_.append(buffer, read);
    }
    return true;
}

void StdioChannel::writeLine(std::string_view line)
{
    const std::string bytes = framed(line);
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const auto chunk = static_cast<DWORD>(std::min<std::size_t>(bytes.size() - offset, 1u << 30));
        DWORD written = 0;
        if (WriteFile(static_cast<HANDLE>(output_), bytes.data() + offset, chunk, &written, nullptr) == 0)
            throw std::runtime_error("StdioChannel: WriteFile failed, error " + std::to_string(GetLastError()));
        offset += written;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// SocketChannel

SocketChannel::SocketChannel() : listener_(INVALID_SOCKET), connection_(INVALID_SOCKET)
{
    WSADATA data{};
    const int started = WSAStartup(MAKEWORD(2, 2), &data);
    if (started != 0 || data.wVersion != 0x0202) {
        std::fprintf(stderr, "internal: WSAStartup failed (result %d, version 0x%04X)\n", started,
                     static_cast<unsigned>(data.wVersion));
        std::fflush(stderr);
        if (started == 0)
            WSACleanup();
        std::exit(static_cast<int>(ExitCode::Internal)); // plan §3.2.8: exit 5 before `ready`
    }

    auto fail = [this](const char* what) {
        const int error = WSAGetLastError();
        if (listener_ != INVALID_SOCKET)
            closesocket(listener_);
        WSACleanup();
        throw std::runtime_error(std::string("SocketChannel: ") + what + " failed, WSA error " +
                                 std::to_string(error));
    };

    listener_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener_ == INVALID_SOCKET)
        fail("socket");

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = 0; // the system picks the port; getsockname reports it
    if (inet_pton(AF_INET, "127.0.0.1", &address.sin_addr) != 1) // loopback only (FR-082)
        fail("inet_pton");
    if (bind(listener_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR)
        fail("bind");
    if (listen(listener_, 1) == SOCKET_ERROR)
        fail("listen");

    sockaddr_in bound{};
    int boundSize = sizeof(bound);
    if (getsockname(listener_, reinterpret_cast<sockaddr*>(&bound), &boundSize) == SOCKET_ERROR)
        fail("getsockname");
    port_ = ntohs(bound.sin_port);
}

SocketChannel::~SocketChannel()
{
    if (connection_ != INVALID_SOCKET)
        closesocket(connection_);
    if (listener_ != INVALID_SOCKET)
        closesocket(listener_);
    WSACleanup();
}

uint16_t SocketChannel::port() const noexcept
{
    return port_;
}

void SocketChannel::acceptOne()
{
    if (listener_ == INVALID_SOCKET)
        throw std::logic_error("SocketChannel::acceptOne: the one connection was already accepted");
    const SOCKET accepted = accept(listener_, nullptr, nullptr);
    if (accepted == INVALID_SOCKET)
        throw std::runtime_error("SocketChannel: accept failed, WSA error " + std::to_string(WSAGetLastError()));
    closesocket(listener_); // one client only
    listener_ = INVALID_SOCKET;

    // Small request / reply lines: without this, Nagle's algorithm holds a reply back until the previous segment is
    // acknowledged, and the round trips of FR-060 would measure the delayed-ACK timer instead of the transport.
    const DWORD noDelay = TRUE;
    if (setsockopt(accepted, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay),
                   sizeof(noDelay)) == SOCKET_ERROR) {
        const int error = WSAGetLastError();
        closesocket(accepted);
        throw std::runtime_error("SocketChannel: setsockopt(TCP_NODELAY) failed, WSA error " + std::to_string(error));
    }
    connection_ = accepted;
}

bool SocketChannel::readLine(std::string& out)
{
    if (connection_ == INVALID_SOCKET)
        return false;
    char buffer[16384];
    while (!takeLine(pending_, out)) {
        const int received = recv(connection_, buffer, static_cast<int>(sizeof(buffer)), 0);
        if (received <= 0)
            return false; // orderly close (0) or error: the channel is closed
        pending_.append(buffer, static_cast<std::size_t>(received));
    }
    return true;
}

void SocketChannel::writeLine(std::string_view line)
{
    if (connection_ == INVALID_SOCKET)
        throw std::logic_error("SocketChannel::writeLine: no connection accepted yet");
    const std::string bytes = framed(line);
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const int chunk = static_cast<int>(std::min<std::size_t>(bytes.size() - offset, 1u << 30));
        const int sent = send(connection_, bytes.data() + offset, chunk, 0);
        if (sent == SOCKET_ERROR)
            throw std::runtime_error("SocketChannel: send failed, WSA error " + std::to_string(WSAGetLastError()));
        offset += static_cast<std::size_t>(sent);
    }
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
