// Krate Demo fixture tests: the shared conformance probe over the fixture (specs/krate-demo-phase17 plan §3.15, §7.2;
// tasks.md T100; SC-011, SC-036, FR-039). The first case is EXPECTED RED until the probe's parts are filled (T110 to
// T117). The walk hook of the support file walks with the list of fixture_frame_list.h.

#include "fixture_conformance_support.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

using CheckNames = std::set<std::string_view>;
using NameList = std::vector<std::string_view>;

[[nodiscard]] bool isCounted(const std::map<std::string, std::size_t>& counts, std::string_view name) {
    const auto count = counts.find(std::string(name));
    return count != counts.end() && count->second > 0;
}

// The words of the contract for this enum that the probe did not use.
template <class Enum>
[[nodiscard]] NameList unusedNames(const std::map<std::string, std::size_t>& counts) {
    NameList unused;
    for (const std::string_view name : Presentation::WireNameTable<Enum>::kNames) {
        if (!isCounted(counts, name))
            unused.push_back(name);
    }
    return unused;
}

// Without the row "any", and without the composite, which the fixture does not have.
[[nodiscard]] NameList checksWithoutComparison(const TestSupport::ConformanceReport& report) {
    NameList names;
    for (const TestSupport::ConformanceCheck& check : TestSupport::kConformanceChecks) {
        if (check.group != TestSupport::kAnyGroup && check.name != "schema.composite" &&
            !isCounted(report.checks, check.name))
            names.push_back(check.name);
    }
    return names;
}

[[nodiscard]] std::vector<Negative> everyNegative() {
    std::vector<Negative> all;
    for (const auto table : {&interfaceNegatives, &behaviourNegatives, &schemaNegatives, &lifecycleNegatives,
                             &threadingNegatives, &hooksNegatives}) {
        std::vector<Negative> rows = table();
        std::move(rows.begin(), rows.end(), std::back_inserter(all));
    }
    return all;
}

[[nodiscard]] CheckNames namesOfProbe() {
    CheckNames names;
    for (const TestSupport::ConformanceCheck& check : TestSupport::kConformanceChecks)
        names.insert(check.name);
    return names;
}

[[nodiscard]] CheckNames expectedNames(std::span<const Negative> negatives) {
    CheckNames names;
    for (const Negative& negative : negatives)
        names.insert(negative.expectedCheck);
    return names;
}

[[nodiscard]] NameList namesOnlyIn(const CheckNames& names, const CheckNames& others) {
    NameList only;
    std::set_difference(names.begin(), names.end(), others.begin(), others.end(), std::back_inserter(only));
    return only;
}

// A failure prints the names.
void checkNone(std::string_view what, const NameList& names) {
    INFO(what);
    CAPTURE(names);
    CHECK(names.empty());
}

} // namespace

TEST_CASE("KrateDemoFixture_PresentationConformance", "[krate-demo][fixture][conformance]") {
    FixtureSession session;
    const TestSupport::PresentationConformanceHooks hooks = conformanceHooks(session);
    TestSupport::ConformanceReport report;
    TestSupport::checkPresentationConformance(hooks, report);   // prints the line, asserts 0 findings

    // SC-011: all eight types and all ten actions.
    checkNone("element types that the probe did not use", unusedNames<Presentation::ElementType>(report.types));
    checkNone("actions that the probe did not use", unusedNames<Presentation::ActionType>(report.actions));
    checkNone("checks without a comparison", checksWithoutComparison(report));
}

// FR-039: a check that no negative expects could be blind, and a name that the probe does not have proves nothing.
TEST_CASE("KrateDemoFixture_ConformanceNegatives_CoverEveryCheck", "[krate-demo][fixture][conformance]") {
    const CheckNames probe = namesOfProbe();
    const std::vector<Negative> negatives = everyNegative();
    checkNone("checks of the probe that no negative expects", namesOnlyIn(probe, expectedNames(negatives)));
    checkNone("names that a negative expects and the probe does not have",
              namesOnlyIn(expectedNames(negatives), probe));

    // The comparison itself, seeded in both directions. Several rows can expect one check, so the row that goes is the
    // only one of its check.
    const auto onlyRow = std::find_if(negatives.begin(), negatives.end(), [&negatives](const Negative& candidate) {
        return std::count_if(negatives.begin(), negatives.end(), [&candidate](const Negative& other) {
                   return other.expectedCheck == candidate.expectedCheck;
               }) == 1;
    });
    REQUIRE(onlyRow != negatives.end());
    std::vector<Negative> oneLess = negatives;
    oneLess.erase(oneLess.begin() + std::distance(negatives.begin(), onlyRow));
    CHECK(namesOnlyIn(probe, expectedNames(oneLess)) == NameList{onlyRow->expectedCheck});

    std::vector<Negative> oneMore = negatives;
    oneMore.push_back({.name = "a row with a made-up check",
                       .group = TestSupport::kSchemaGroup,
                       .expectedCheck = "schema.no_such_check",
                       .expectedElement = {},
                       .breakIt = {}});
    CHECK(namesOnlyIn(expectedNames(oneMore), probe) == NameList{"schema.no_such_check"});
}

} // namespace Krate::DemoFixture::Test
