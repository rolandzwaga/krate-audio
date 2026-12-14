// Krate Demo Phase 1 host spike: client-area capture through PrintWindow, and SHA-256 (PD6). Never shipped.
#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

namespace KrateDemo::Probe {

struct CaptureResult { int width; int height; double contentScale; std::string sha256; };

// Writes the window's client area to bmpPath (32-bit top-down BMP) and returns the file's SHA-256. Throws
// RpcError{-32016, ...} if PrintWindow fails or the image is uniform, RpcError{-32602, ...} if bmpPath cannot be
// written. UI thread only.
CaptureResult captureClientArea(void* hwnd, const std::filesystem::path& bmpPath, double contentScale);
// Lower-case hex SHA-256 through Windows CNG. Throw std::runtime_error if CNG or the file read fails.
[[nodiscard]] std::string sha256Hex(std::span<const uint8_t> bytes);
[[nodiscard]] std::string sha256File(const std::filesystem::path& path);

} // namespace KrateDemo::Probe
