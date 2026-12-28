// Krate Demo Phase 1 host spike: the protocol channels and the stdout guard (plan §3.2.8, FR-060, FR-061).
// Never shipped.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace KrateDemo::Probe {

class Channel { public: virtual ~Channel() = default; virtual bool readLine(std::string& out) = 0; virtual void writeLine(std::string_view line) = 0; };

// Duplicates STD_OUTPUT_HANDLE as the private protocol handle. With `on`, diverts the process's stdout to strayFile.
class StdoutGuard {
public:
    StdoutGuard(bool on, const std::filesystem::path& strayFile);
    ~StdoutGuard();
    StdoutGuard(const StdoutGuard&) = delete;
    StdoutGuard& operator=(const StdoutGuard&) = delete;

    [[nodiscard]] void* protocolHandle() const noexcept; // a Win32 HANDLE
    [[nodiscard]] uint64_t divertedBytes() const;

private:
    bool on_ = false;
    std::filesystem::path strayFile_;
    void* protocolHandle_ = nullptr; // owned: closed in the destructor, so the channel using it must be gone first
};

// Requests from STD_INPUT_HANDLE, replies to the protocol handle.
class StdioChannel : public Channel {
public:
    explicit StdioChannel(void* protocolHandle);
    bool readLine(std::string& out) override;   // false = channel closed
    void writeLine(std::string_view line) override;

private:
    void* input_ = nullptr;
    void* output_ = nullptr; // not owned (StdoutGuard owns it)
    std::string pending_;    // bytes read but not yet returned as a line (ipc thread only)
};

// A 127.0.0.1-only TCP channel (FR-082).
class SocketChannel : public Channel {
public:
    SocketChannel(); // WSAStartup, bind 127.0.0.1:0, listen
    ~SocketChannel() override;
    SocketChannel(const SocketChannel&) = delete;
    SocketChannel& operator=(const SocketChannel&) = delete;

    [[nodiscard]] uint16_t port() const noexcept;
    void acceptOne();
    bool readLine(std::string& out) override;   // false = channel closed
    void writeLine(std::string_view line) override;

private:
    uintptr_t listener_; // a Winsock SOCKET (UINT_PTR); INVALID_SOCKET when closed
    uintptr_t connection_;
    uint16_t port_ = 0;
    std::string pending_; // bytes read but not yet returned as a line (ipc thread only)
};

} // namespace KrateDemo::Probe
