#pragma once
// Krate Demo fixture tests: unwrapping a std::optional a test requires (SC-010, clang-tidy).
// bugprone-unchecked-optional-access cannot see that a failed Catch2 REQUIRE ends the test (the throw comes from a
// handler the analysis does not follow), so after REQUIRE(x.has_value()) it still calls every *x and x-> unchecked.
// requireValue reports a missing value through REQUIRE, then checks again in a form the analysis follows; the second
// check never fires, because a failed REQUIRE has already thrown.

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <stdexcept>

namespace Krate::DemoFixture::Test {

template <class T>
[[nodiscard]] const T& requireValue(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    if (!value.has_value())
        throw std::logic_error("requireValue: REQUIRE did not end the test");
    return *value;
}

template <class T>
[[nodiscard]] T& requireValue(std::optional<T>& value) {
    REQUIRE(value.has_value());
    if (!value.has_value())
        throw std::logic_error("requireValue: REQUIRE did not end the test");
    return *value;
}

// A temporary optional would leave the returned reference dangling: name it first.
template <class T>
void requireValue(const std::optional<T>&& value) = delete;

} // namespace Krate::DemoFixture::Test
