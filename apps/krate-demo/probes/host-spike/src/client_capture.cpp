#if defined(_WIN32)

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>

#include "client_capture.h"

#include "rpc_server.h"

#include <array>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>

// Plan §3.2.7 and PD6. captureClientArea is never run by an agent: window mode is a user lane (L1, DS2).

namespace KrateDemo::Probe {

namespace {

// SHA-256 through Windows CNG: BCryptOpenAlgorithmProvider(BCRYPT_SHA256_ALGORITHM), BCryptCreateHash,
// BCryptHashData, BCryptFinishHash. A null hash-object buffer of size 0 lets CNG allocate it, freed by
// BCryptDestroyHash (Windows 7 and later):
// https://learn.microsoft.com/en-us/windows/win32/api/bcrypt/nf-bcrypt-bcryptcreatehash
class Sha256 {
public:
    Sha256()
    {
        check(BCryptOpenAlgorithmProvider(&alg_, BCRYPT_SHA256_ALGORITHM, nullptr, 0), "BCryptOpenAlgorithmProvider");
        const NTSTATUS created = BCryptCreateHash(alg_, &hash_, nullptr, 0, nullptr, 0, 0);
        if (created < 0) {
            // The destructor does not run when the constructor throws.
            BCryptCloseAlgorithmProvider(alg_, 0);
            alg_ = nullptr;
            check(created, "BCryptCreateHash");
        }
    }
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;
    ~Sha256()
    {
        if (hash_ != nullptr)
            BCryptDestroyHash(hash_);
        if (alg_ != nullptr)
            BCryptCloseAlgorithmProvider(alg_, 0);
    }

    void update(const uint8_t* data, size_t size)
    {
        while (size > 0) {
            const ULONG chunk = size > std::numeric_limits<ULONG>::max() ? std::numeric_limits<ULONG>::max()
                                                                           : static_cast<ULONG>(size);
            // BCryptHashData's PUCHAR is _In_reads_bytes_ (bcrypt.h): it only reads the input.
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-const-cast)
            check(BCryptHashData(hash_, const_cast<PUCHAR>(data), chunk, 0), "BCryptHashData");
            data += chunk;
            size -= chunk;
        }
    }

    std::string hex()
    {
        std::array<UCHAR, 32> digest{};
        check(BCryptFinishHash(hash_, digest.data(), static_cast<ULONG>(digest.size()), 0), "BCryptFinishHash");
        static constexpr char kDigits[] = "0123456789abcdef";
        std::string out;
        out.reserve(digest.size() * 2);
        for (const UCHAR byte : digest) {
            out.push_back(kDigits[byte >> 4]);
            out.push_back(kDigits[byte & 0x0F]);
        }
        return out;
    }

private:
    static void check(NTSTATUS status, const char* call)
    {
        if (status < 0) // NT_SUCCESS is status >= 0 (ntdef.h); bcrypt.h does not define it
            throw std::runtime_error(std::string(call) + " failed");
    }

    BCRYPT_ALG_HANDLE alg_ = nullptr;
    BCRYPT_HASH_HANDLE hash_ = nullptr;
};

RpcError captureFailed(const std::string& reason)
{
    return RpcError{-32016, "capture failed: " + reason, {{"reason", reason}}};
}

// The GDI objects of one capture, released in reverse order on every path.
struct GdiCapture {
    HWND hwnd = nullptr;
    HDC windowDc = nullptr;
    HDC memDc = nullptr;
    HBITMAP dib = nullptr;
    HGDIOBJ previous = nullptr;

    GdiCapture() = default;
    GdiCapture(const GdiCapture&) = delete;
    GdiCapture& operator=(const GdiCapture&) = delete;
    ~GdiCapture()
    {
        if (memDc != nullptr && previous != nullptr)
            SelectObject(memDc, previous);
        if (dib != nullptr)
            DeleteObject(dib);
        if (memDc != nullptr)
            DeleteDC(memDc);
        if (windowDc != nullptr)
            ReleaseDC(hwnd, windowDc);
    }
};

std::string utf8Of(const std::filesystem::path& path)
{
    const auto u8 = path.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

template <typename T>
void appendBytes(std::vector<uint8_t>& out, const T& value)
{
    const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
    out.insert(out.end(), bytes, bytes + sizeof(T));
}

} // namespace

CaptureResult captureClientArea(void* hwnd, const std::filesystem::path& bmpPath, double contentScale)
{
    const auto window = static_cast<HWND>(hwnd);
    RECT client{};
    if (window == nullptr || GetClientRect(window, &client) == 0)
        throw captureFailed("GetClientRect failed");
    const LONG width = client.right - client.left;
    const LONG height = client.bottom - client.top;
    if (width <= 0 || height <= 0)
        throw captureFailed("empty client area");

    // A 32-bit top-down DIB section (negative biHeight), the BMP's own header.
    BITMAPINFOHEADER header{};
    header.biSize = sizeof(BITMAPINFOHEADER);
    header.biWidth = width;
    header.biHeight = -height;
    header.biPlanes = 1;
    header.biBitCount = 32;
    header.biCompression = BI_RGB;
    const size_t pixelBytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
    header.biSizeImage = static_cast<DWORD>(pixelBytes);

    BITMAPINFO info{};
    info.bmiHeader = header;

    std::vector<uint8_t> pixels(pixelBytes);
    {
        GdiCapture gdi;
        gdi.hwnd = window;
        gdi.windowDc = GetDC(window);
        if (gdi.windowDc == nullptr)
            throw captureFailed("GetDC failed");
        gdi.memDc = CreateCompatibleDC(gdi.windowDc);
        if (gdi.memDc == nullptr)
            throw captureFailed("CreateCompatibleDC failed");
        void* bits = nullptr;
        gdi.dib = CreateDIBSection(gdi.windowDc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (gdi.dib == nullptr || bits == nullptr)
            throw captureFailed("CreateDIBSection failed");
        gdi.previous = SelectObject(gdi.memDc, gdi.dib);

        // PD6: PW_RENDERFULLCONTENT (winuser.h, _WIN32_WINNT >= 0x0603) for the DirectComposition child; R2 if it
        // gives a black image (the fallback, Windows Graphics Capture, is not built now).
        if (PrintWindow(window, gdi.memDc, PW_CLIENTONLY | PW_RENDERFULLCONTENT) == 0)
            throw captureFailed("PrintWindow returned 0");
        GdiFlush();
        std::memcpy(pixels.data(), bits, pixelBytes);
    }

    // A uniform image is never a capture (PD6): a black PrintWindow result must not pass a check. The fourth byte is
    // not a colour channel in a BI_RGB DIB, so only B, G and R are compared.
    bool uniform = true;
    for (size_t i = 4; i < pixelBytes && uniform; i += 4)
        uniform = pixels[i] == pixels[0] && pixels[i + 1] == pixels[1] && pixels[i + 2] == pixels[2];
    if (uniform)
        throw captureFailed("uniform image");

    // BITMAPFILEHEADER + BITMAPINFOHEADER, 32 bpp, top-down.
    BITMAPFILEHEADER fileHeader{};
    fileHeader.bfType = 0x4D42; // "BM"
    fileHeader.bfOffBits = static_cast<DWORD>(sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER));
    fileHeader.bfSize = static_cast<DWORD>(fileHeader.bfOffBits + pixelBytes);

    std::vector<uint8_t> file;
    file.reserve(fileHeader.bfSize);
    appendBytes(file, fileHeader);
    appendBytes(file, header);
    file.insert(file.end(), pixels.begin(), pixels.end());

    {
        std::ofstream out(bmpPath, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
        if (!out)
            throw RpcError{-32602, "could not write the capture file", {{"path", utf8Of(bmpPath)}}};
    }

    return CaptureResult{static_cast<int>(width), static_cast<int>(height), contentScale, sha256Hex(file)};
}

std::string sha256Hex(std::span<const uint8_t> bytes)
{
    Sha256 hash;
    hash.update(bytes.data(), bytes.size());
    return hash.hex();
}

std::string sha256File(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("cannot open " + utf8Of(path));
    Sha256 hash;
    std::vector<char> buffer(1 << 16);
    while (in) {
        in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const auto got = in.gcount();
        if (got > 0)
            hash.update(reinterpret_cast<const uint8_t*>(buffer.data()), static_cast<size_t>(got));
    }
    if (in.bad())
        throw std::runtime_error("cannot read " + utf8Of(path));
    return hash.hex();
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
