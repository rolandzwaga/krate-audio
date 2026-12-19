// Krate Demo host tests: the slate pattern against the golden file (specs/krate-demo-phase9 plan §7.1 row
// KrateDemoHost_SlatePatternGolden, PD2; tasks T034). data/slate-pattern-golden.json is written by T012 from
// src/capture/slate.ts's slateCells; the C++ encoder must match it independently (one source of truth, PD2).

#include "slate_pattern.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <utility>
#include <vector>

namespace {

namespace SlatePattern = Krate::DemoHost::SlatePattern;
using json = nlohmann::json;

json readGolden()
{
    const std::filesystem::path file = std::filesystem::path(KRATE_DEMO_REPO_ROOT) / "apps" / "krate-demo" / "host" /
                                       "tests" / "data" / "slate-pattern-golden.json";
    std::ifstream in(file, std::ios::binary);
    REQUIRE(in.good());
    return json::parse(in);
}

// BT.601 luma into the limited range, rounded half up (src/capture/slate.ts bgraToLimitedLuma): black 16, white 235.
// `pixels` holds BGRA in memory order (B in the low byte of each 32-bit value on this little-endian target).
std::vector<std::uint8_t> toLimitedLuma(const std::vector<std::uint32_t>& pixels)
{
    std::vector<std::uint8_t> luma(pixels.size());
    for (std::size_t i = 0; i < pixels.size(); ++i)
    {
        const double b = static_cast<double>(pixels[i] & 0xFFu);
        const double g = static_cast<double>((pixels[i] >> 8) & 0xFFu);
        const double r = static_cast<double>((pixels[i] >> 16) & 0xFFu);
        const double y = 16.0 + 219.0 * (0.299 * r + 0.587 * g + 0.114 * b) / 255.0;
        luma[i] = static_cast<std::uint8_t>(std::floor(y + 0.5));
    }
    return luma;
}

std::vector<std::uint8_t> renderedLuma(std::uint32_t token, std::int32_t width, std::int32_t height)
{
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    REQUIRE(SlatePattern::renderBgra(token, width, height, pixels));
    return toLimitedLuma(pixels);
}

// Paints cell (row, column) of a width x height luma plane with the opposite of its colour.
void flipCell(std::vector<std::uint8_t>& luma, std::int32_t width, std::int32_t height, int row, int column)
{
    const auto [x0, x1] = SlatePattern::columnSpan(column, width);
    const auto [y0, y1] = SlatePattern::rowSpan(row, height);
    const std::uint8_t current = luma[static_cast<std::size_t>(y0) * static_cast<std::size_t>(width) +
                                      static_cast<std::size_t>(x0)];
    const std::uint8_t flipped = current >= 126 ? std::uint8_t{16} : std::uint8_t{235};
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            luma[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] =
                flipped;
}

constexpr std::array<std::uint32_t, 5> kGoldenTokens{0u, 1u, 0xFFFFFFFFu, 0x12345678u, 0xA5A5A5A5u};

} // namespace

TEST_CASE("KrateDemoHost_SlatePatternGolden", "[krate-demo][host][slate]")
{
    SECTION("crc16 is CRC-16/CCITT-FALSE: check value 0x29B1 over \"123456789\"")
    {
        constexpr std::array<std::uint8_t, 9> check{0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39};
        CHECK(SlatePattern::crc16CcittFalse(check) == 0x29B1u);
        // crc16(token) is the same CRC over the token's four bytes, big-endian.
        constexpr std::array<std::uint8_t, 4> bytes{0x12, 0x34, 0x56, 0x78};
        CHECK(SlatePattern::crc16(0x12345678u) == SlatePattern::crc16CcittFalse(bytes));
    }

    SECTION("cells equals the golden file for the five tokens")
    {
        const json golden = readGolden();
        REQUIRE(golden.at("format").get<int>() == 1);
        const json& tokens = golden.at("tokens");
        REQUIRE(tokens.size() == kGoldenTokens.size());
        for (std::size_t t = 0; t < kGoldenTokens.size(); ++t)
        {
            const json& entry = tokens.at(t);
            const auto token = entry.at("token").get<std::uint32_t>();
            CHECK(token == kGoldenTokens[t]);
            const auto expected = entry.at("cells").get<std::vector<int>>();
            REQUIRE(expected.size() == static_cast<std::size_t>(SlatePattern::kColumns * SlatePattern::kRows));
            const auto actual = SlatePattern::cells(token);
            for (std::size_t i = 0; i < expected.size(); ++i)
            {
                INFO("token " << token << " cell " << i);
                CHECK(std::cmp_equal(actual[i], expected[i]));
            }
        }
    }

    SECTION("the spans tile the region exactly")
    {
        CHECK(SlatePattern::columnSpan(0, 600) == std::pair<int, int>{0, 37});
        CHECK(SlatePattern::columnSpan(1, 600) == std::pair<int, int>{37, 75});
        CHECK(SlatePattern::columnSpan(15, 600) == std::pair<int, int>{562, 600});
        CHECK(SlatePattern::rowSpan(0, 400) == std::pair<int, int>{0, 40});
        CHECK(SlatePattern::rowSpan(9, 400) == std::pair<int, int>{360, 400});
        CHECK(SlatePattern::columnSpan(0, 128) == std::pair<int, int>{0, 8});
        CHECK(SlatePattern::rowSpan(9, 80) == std::pair<int, int>{72, 80});
    }

    SECTION("renderBgra writes the cells in black and white, alpha 255")
    {
        constexpr std::int32_t w = 600;
        constexpr std::int32_t h = 400;
        std::vector<std::uint32_t> pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
        REQUIRE(SlatePattern::renderBgra(0x12345678u, w, h, pixels));
        const auto cells = SlatePattern::cells(0x12345678u);
        for (int r = 0; r < SlatePattern::kRows; ++r)
        {
            for (int c = 0; c < SlatePattern::kColumns; ++c)
            {
                const auto [x0, x1] = SlatePattern::columnSpan(c, w);
                const auto [y0, y1] = SlatePattern::rowSpan(r, h);
                const std::uint32_t want =
                    cells[(static_cast<std::size_t>(r) * static_cast<std::size_t>(SlatePattern::kColumns)) +
                          static_cast<std::size_t>(c)] == 1
                        ? 0xFFFFFFFFu
                        : 0xFF000000u;
                CHECK(pixels[static_cast<std::size_t>(y0) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x0)] == want);
                CHECK(pixels[static_cast<std::size_t>(y1 - 1) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x1 - 1)] == want);
            }
        }
        // Below 128 x 80, or a buffer smaller than the region: refused.
        std::vector<std::uint32_t> small(std::size_t{127} * std::size_t{80});
        CHECK_FALSE(SlatePattern::renderBgra(1u, 127, 80, small));
        CHECK_FALSE(SlatePattern::renderBgra(1u, 600, 400, small));
    }

    SECTION("decodeLuma of renderBgra gives the token back at 128 x 80, 600 x 400 and 960 x 600")
    {
        constexpr std::array<std::pair<std::int32_t, std::int32_t>, 3> sizes{{{128, 80}, {600, 400}, {960, 600}}};
        for (const auto& [w, h] : sizes)
        {
            for (const std::uint32_t token : kGoldenTokens)
            {
                INFO(w << " x " << h << " token " << token);
                const auto luma = renderedLuma(token, w, h);
                const std::optional<std::uint32_t> decoded = SlatePattern::decodeLuma(luma, w, h, w);
                REQUIRE(decoded.has_value());
                CHECK(*decoded == token);
            }
        }
    }

    SECTION("decodeLuma honours the stride")
    {
        constexpr std::int32_t w = 128;
        constexpr std::int32_t h = 80;
        constexpr std::int32_t stride = 136;
        const auto tight = renderedLuma(0xA5A5A5A5u, w, h);
        std::vector<std::uint8_t> padded(static_cast<std::size_t>(stride) * static_cast<std::size_t>(h), std::uint8_t{126});
        for (std::int32_t y = 0; y < h; ++y)
            for (std::int32_t x = 0; x < w; ++x)
                padded[static_cast<std::size_t>(y) * static_cast<std::size_t>(stride) + static_cast<std::size_t>(x)] =
                    tight[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
        const auto decoded = SlatePattern::decodeLuma(padded, w, h, stride);
        REQUIRE(decoded.has_value());
        CHECK(*decoded == 0xA5A5A5A5u);
    }

    SECTION("one flipped cell fails the error check")
    {
        constexpr std::int32_t w = 600;
        constexpr std::int32_t h = 400;
        const auto clean = renderedLuma(0x12345678u, w, h);
        REQUIRE(SlatePattern::decodeLuma(clean, w, h, w) == std::optional<std::uint32_t>{0x12345678u});

        auto ring = clean;
        flipCell(ring, w, h, 0, 7); // a ring cell
        CHECK_FALSE(SlatePattern::decodeLuma(ring, w, h, w).has_value());

        auto data = clean;
        flipCell(data, w, h, 4, 6); // a data cell: its Manchester pair no longer differs
        CHECK_FALSE(SlatePattern::decodeLuma(data, w, h, w).has_value());

        // An all-grey frame is no slate.
        const std::vector<std::uint8_t> grey(static_cast<std::size_t>(w) * static_cast<std::size_t>(h),std::uint8_t{126});
        CHECK_FALSE(SlatePattern::decodeLuma(grey, w, h, w).has_value());
    }
}
