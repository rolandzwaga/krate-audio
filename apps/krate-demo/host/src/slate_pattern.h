// Krate Demo host: the slate pattern, format 1 (specs/krate-demo-phase9 plan PD2, §3.14). Header-only, std only.
// A 16 x 10 grid over the whole client area, black and white only: a checkered ring of 48 cells and 56 Manchester bits
// (the 32-bit token, its CRC-16/CCITT-FALSE, the format marker 0xA5). The C++ encoder and src/capture/slate.ts each
// match apps/krate-demo/host/tests/data/slate-pattern-golden.json (KrateDemoHost_SlatePatternGolden).
//
// PD2's rules, as src/capture/slate.ts implements them:
// - column c spans x in [floor(c * W / 16), floor((c + 1) * W / 16)), row r spans y in [floor(r * H / 10), ...);
// - ring (row 0, row 9, column 0, column 15): white when (r + c) is odd;
// - data: the 14 x 8 interior cells, row-major, two cells per bit (1 = white then black, 0 = black then white), most
//   significant bit first: token (32), CRC (16), marker (8);
// - decision: a cell's mean Y over its inner half (the middle 50 % in each axis) is white when >= 126; the error check
//   is the ring, every Manchester pair differing, the marker and the CRC.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace Krate::DemoHost::SlatePattern {

inline constexpr int kColumns = 16;
inline constexpr int kRows = 10;
inline constexpr int kMinCellPx = 8;                 // smallest region 128 x 80 (FR-031)
inline constexpr std::uint8_t kFormatMarker = 0xA5;

namespace detail {

inline constexpr int kCellCount = kColumns * kRows;
inline constexpr int kDataColumns = kColumns - 2;
inline constexpr int kDataBits = 56;
inline constexpr std::int64_t kWhiteThreshold = 126; // PD2: the measured Y of #808080
inline constexpr std::uint32_t kWhitePixel = 0xFFFFFFFFu; // B, G, R, A = 255 (little-endian BGRA)
inline constexpr std::uint32_t kBlackPixel = 0xFF000000u; // B, G, R = 0, A = 255

[[nodiscard]] constexpr bool isRing(int row, int column) noexcept
{
    return row == 0 || row == kRows - 1 || column == 0 || column == kColumns - 1;
}

[[nodiscard]] constexpr std::uint8_t ringColour(int row, int column) noexcept
{
    return (row + column) % 2 == 1 ? std::uint8_t{1} : std::uint8_t{0};
}

// The cell index of data cell k (0..111), row-major over the 14 x 8 interior.
[[nodiscard]] constexpr std::size_t dataCellIndex(int k) noexcept
{
    return static_cast<std::size_t>((1 + k / kDataColumns) * kColumns + 1 + k % kDataColumns);
}

// floor(index * extent / divisions) for non-negative operands, in 64 bits.
[[nodiscard]] constexpr int gridLine(int index, int extent, int divisions) noexcept
{
    return static_cast<int>(static_cast<std::int64_t>(index) * extent / divisions);
}

} // namespace detail

// CRC-16/CCITT-FALSE (polynomial 0x1021, initial 0xFFFF, no reflection, no final XOR) over `bytes`. Check value over
// "123456789": 0x29B1.
[[nodiscard]] inline std::uint16_t crc16CcittFalse(std::span<const std::uint8_t> bytes) noexcept
{
    std::uint32_t crc = 0xFFFFu;
    for (const std::uint8_t byte : bytes)
    {
        crc ^= static_cast<std::uint32_t>(byte) << 8;
        for (int i = 0; i < 8; ++i)
            crc = (crc & 0x8000u) != 0 ? ((crc << 1) ^ 0x1021u) & 0xFFFFu : (crc << 1) & 0xFFFFu;
    }
    return static_cast<std::uint16_t>(crc);
}

// CRC-16/CCITT-FALSE (polynomial 0x1021, initial 0xFFFF, no reflection, no final XOR) over the token's four bytes,
// big-endian.
[[nodiscard]] inline std::uint16_t crc16(std::uint32_t token) noexcept
{
    const std::array<std::uint8_t, 4> bytes{
        static_cast<std::uint8_t>(token >> 24), static_cast<std::uint8_t>(token >> 16),
        static_cast<std::uint8_t>(token >> 8), static_cast<std::uint8_t>(token)};
    return crc16CcittFalse(bytes);
}

// The 160 cell colours, row-major: 1 = white, 0 = black.
[[nodiscard]] inline std::array<std::uint8_t, kColumns * kRows> cells(std::uint32_t token) noexcept
{
    std::array<std::uint8_t, kColumns * kRows> out{};
    for (int r = 0; r < kRows; ++r)
        for (int c = 0; c < kColumns; ++c)
            if (detail::isRing(r, c))
                out[static_cast<std::size_t>(r * kColumns + c)] = detail::ringColour(r, c);

    // The 56 bits, most significant first: token (32), CRC (16), marker (8).
    const std::uint64_t word = (static_cast<std::uint64_t>(token) << 24) |
                               (static_cast<std::uint64_t>(crc16(token)) << 8) |
                               static_cast<std::uint64_t>(kFormatMarker);
    for (int i = 0; i < detail::kDataBits; ++i)
    {
        const auto bit = static_cast<std::uint8_t>((word >> (detail::kDataBits - 1 - i)) & 1u);
        out[detail::dataCellIndex(2 * i)] = bit;
        out[detail::dataCellIndex(2 * i + 1)] = static_cast<std::uint8_t>(1u - bit);
    }
    return out;
}

// Column `column` of a region `width` px wide spans x in [first, second) = [floor(c * W / 16), floor((c + 1) * W / 16)).
[[nodiscard]] inline std::pair<int, int> columnSpan(int column, int width) noexcept
{
    return {detail::gridLine(column, width, kColumns), detail::gridLine(column + 1, width, kColumns)};
}

// Row `row` of a region `height` px high spans y in [first, second) = [floor(r * H / 10), floor((r + 1) * H / 10)).
[[nodiscard]] inline std::pair<int, int> rowSpan(int row, int height) noexcept
{
    return {detail::gridLine(row, height, kRows), detail::gridLine(row + 1, height, kRows)};
}

// Writes the token's pattern into `pixels` (width x height BGRA, alpha 255, row-major, no padding). False when the size
// is below 128 x 80 or `pixels` is smaller than width x height.
[[nodiscard]] inline bool renderBgra(std::uint32_t token, std::int32_t width, std::int32_t height,
                                     std::span<std::uint32_t> pixels) noexcept
{
    if (width < kColumns * kMinCellPx || height < kRows * kMinCellPx)
        return false;
    const auto w = static_cast<std::size_t>(width);
    if (pixels.size() < w * static_cast<std::size_t>(height))
        return false;

    const auto colours = cells(token);
    for (int r = 0; r < kRows; ++r)
    {
        const auto [y0, y1] = rowSpan(r, height);
        for (int c = 0; c < kColumns; ++c)
        {
            const auto [x0, x1] = columnSpan(c, width);
            const std::uint32_t value = colours[static_cast<std::size_t>(r * kColumns + c)] == 1 ? detail::kWhitePixel
                                                                                                 : detail::kBlackPixel;
            for (int y = y0; y < y1; ++y)
            {
                const std::size_t row = static_cast<std::size_t>(y) * w;
                for (int x = x0; x < x1; ++x)
                    pixels[row + static_cast<std::size_t>(x)] = value;
            }
        }
    }
    return true;
}

// Test use: decodes a full-frame slate from a luma plane (PD2's decision rule); empty when the error check fails.
[[nodiscard]] inline std::optional<std::uint32_t> decodeLuma(std::span<const std::uint8_t> luma, std::int32_t width,
                                                             std::int32_t height, std::int32_t stride) noexcept
{
    if (width < kColumns || height < kRows || stride < width)
        return std::nullopt;
    const auto pitch = static_cast<std::size_t>(stride);
    if (luma.size() < pitch * static_cast<std::size_t>(height - 1) + static_cast<std::size_t>(width))
        return std::nullopt;

    std::array<std::uint8_t, detail::kCellCount> colour{};
    for (int r = 0; r < kRows; ++r)
    {
        const auto [y0, y1] = rowSpan(r, height);
        const int iy0 = y0 + (y1 - y0) / 4; // the inner half: the middle 50 % in each axis
        const int iy1 = y1 - (y1 - y0) / 4;
        for (int c = 0; c < kColumns; ++c)
        {
            const auto [x0, x1] = columnSpan(c, width);
            const int ix0 = x0 + (x1 - x0) / 4;
            const int ix1 = x1 - (x1 - x0) / 4;
            std::int64_t sum = 0;
            for (int y = iy0; y < iy1; ++y)
            {
                const std::size_t row = static_cast<std::size_t>(y) * pitch;
                for (int x = ix0; x < ix1; ++x)
                    sum += luma[row + static_cast<std::size_t>(x)];
            }
            const std::int64_t count = static_cast<std::int64_t>(ix1 - ix0) * (iy1 - iy0);
            const std::uint8_t decided = count > 0 && sum >= detail::kWhiteThreshold * count ? std::uint8_t{1}
                                                                                                    : std::uint8_t{0};
            if (detail::isRing(r, c) && decided != detail::ringColour(r, c))
                return std::nullopt;
            colour[static_cast<std::size_t>(r * kColumns + c)] = decided;
        }
    }

    std::uint64_t word = 0;
    for (int i = 0; i < detail::kDataBits; ++i)
    {
        const std::uint8_t first = colour[detail::dataCellIndex(2 * i)];
        if (first == colour[detail::dataCellIndex(2 * i + 1)])
            return std::nullopt;
        word = (word << 1) | first;
    }
    const auto token = static_cast<std::uint32_t>(word >> 24);
    const auto crc = static_cast<std::uint16_t>((word >> 8) & 0xFFFFu);
    const auto marker = static_cast<std::uint8_t>(word & 0xFFu);
    if (marker != kFormatMarker || crc != crc16(token))
        return std::nullopt;
    return token;
}

} // namespace Krate::DemoHost::SlatePattern
