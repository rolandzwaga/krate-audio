// ==============================================================================
// Seraphis perf estimators: paired, interleaved differences and median readings
// ==============================================================================
// WHY (2026-12-01, user ruling: a verdict must be about the code, not the machine).
// The delta cases used to subtract two best-of-16 minima measured seconds apart:
// on this box each minimum moved +-300 us run to run, against bounds of 10.7 us
// (SC-009(a)), 106.7 us (SC-031) and 285.9 us (SC-014 arm 7), so the verdict
// followed boost clocks, thermal state and background load rather than the code.
//
// PAIRED, INTERLEAVED. Each pair times one window of the SUBJECT and one of the
// BASE back to back, the order alternating every pair, and the statistic is the
// MEDIAN of the per-pair differences. Drift slower than one pair is common-mode
// and subtracts out; a preemption lands in one pair and the median ignores it.
// The 95 % interval is distribution-free (order statistics of the median), so a
// reader sees how well the run resolved the bound.
//
// ABSOLUTE READINGS (a baseline gate): the MEDIAN of N windows after a warm-up,
// not the minimum. The minimum picks whichever window ran in a boost burst; the
// median reads the clock the machine actually sustains.
//
// Nothing here moves a bound, a ceiling, a baseline or a workload: callers keep
// their constants and time at least as many units as before.
// ==============================================================================
#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace SeraphisTest::Perf {

[[nodiscard]] inline double median(std::vector<double> v) {
    if (v.empty()) {
        return 0.0;
    }
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return ((n % 2u) == 1u) ? v[n / 2u] : (0.5 * (v[(n / 2u) - 1u] + v[n / 2u]));
}

/// A median with its distribution-free 95 % interval: the order statistics at ranks
/// (n+1)/2 -+ 0.98 sqrt(n), i.e. the binomial interval for the median.
struct MedianCi {
    double median = 0.0;
    double lo = 0.0;
    double hi = 0.0;
    std::size_t n = 0;
};

[[nodiscard]] inline MedianCi medianWithCi(std::vector<double> v) {
    MedianCi out;
    out.n = v.size();
    if (v.empty()) {
        return out;
    }
    std::sort(v.begin(), v.end());
    const auto n = static_cast<double>(v.size());
    const double half = 0.98 * std::sqrt(n);
    const auto rank = [&](double r) {
        const double clamped = std::clamp(r, 1.0, n);
        return v[static_cast<std::size_t>(clamped) - 1u];
    };
    out.median = median(v);
    out.lo = rank(std::floor(((n + 1.0) / 2.0) - half));
    out.hi = rank(std::ceil(((n + 1.0) / 2.0) + half));
    return out;
}

/// One call of `fn` between two steady_clock reads, in ns.
template <typename Fn>
[[nodiscard]] double timedNs(const Fn& fn) {
    const auto start = std::chrono::steady_clock::now();
    fn();
    const auto end = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::nano>(end - start).count();
}

struct PairedResult {
    MedianCi diff;              ///< subject - base, per pair: THE STATISTIC
    double subjectMedianNs = 0; ///< per-unit, reported
    double baseMedianNs = 0;    ///< per-unit, reported
};

/// `pairs` pairs of windows, each window `windowUnits` units. `subjectUnit()` and
/// `baseUnit()` run ONE unit and return that unit's TIMED ns (the callee brackets
/// exactly the subject, so an untimed prelude stays outside the clock). The
/// subject runs first on even pairs and second on odd ones.
template <typename SubjectUnit, typename BaseUnit>
[[nodiscard]] PairedResult pairedMedianDiff(int pairs, int windowUnits, const SubjectUnit& subjectUnit,
                                            const BaseUnit& baseUnit) {
    std::vector<double> diffs;
    std::vector<double> subject;
    std::vector<double> base;
    diffs.reserve(static_cast<std::size_t>(pairs));
    subject.reserve(static_cast<std::size_t>(pairs));
    base.reserve(static_cast<std::size_t>(pairs));
    const auto window = [windowUnits](const auto& unit) {
        double ns = 0.0;
        for (int u = 0; u < windowUnits; ++u) {
            ns += unit();
        }
        return ns / static_cast<double>(windowUnits);
    };
    for (int p = 0; p < pairs; ++p) {
        double s = 0.0;
        double b = 0.0;
        if ((p % 2) == 0) {
            s = window(subjectUnit);
            b = window(baseUnit);
        } else {
            b = window(baseUnit);
            s = window(subjectUnit);
        }
        diffs.push_back(s - b);
        subject.push_back(s);
        base.push_back(b);
    }
    PairedResult out;
    out.diff = medianWithCi(std::move(diffs));
    out.subjectMedianNs = median(std::move(subject));
    out.baseMedianNs = median(std::move(base));
    return out;
}

struct RatioResult {
    MedianCi ratio;               ///< subject / reference, per pair: THE STATISTIC
    double subjectMedianNs = 0;   ///< per unit, reported
    double referenceMedianNs = 0; ///< per unit, reported
};

/// Like pairedMedianDiff, but the statistic is the median of the per-pair RATIOS
/// subject / reference (a machine-normalized reading: a clock or thermal change
/// that scales both units cancels in each pair).
template <typename SubjectUnit, typename ReferenceUnit>
[[nodiscard]] RatioResult pairedMedianRatio(int pairs, const SubjectUnit& subjectUnit,
                                            const ReferenceUnit& referenceUnit) {
    std::vector<double> ratios;
    std::vector<double> subject;
    std::vector<double> reference;
    ratios.reserve(static_cast<std::size_t>(pairs));
    subject.reserve(static_cast<std::size_t>(pairs));
    reference.reserve(static_cast<std::size_t>(pairs));
    for (int p = 0; p < pairs; ++p) {
        double s = 0.0;
        double r = 0.0;
        if ((p % 2) == 0) {
            s = subjectUnit();
            r = referenceUnit();
        } else {
            r = referenceUnit();
            s = subjectUnit();
        }
        if (r > 0.0) {
            ratios.push_back(s / r);
        }
        subject.push_back(s);
        reference.push_back(r);
    }
    RatioResult out;
    out.ratio = medianWithCi(std::move(ratios));
    out.subjectMedianNs = median(std::move(subject));
    out.referenceMedianNs = median(std::move(reference));
    return out;
}

/// The median over `windows` windows of `callsPerWindow` calls each, per call.
template <typename Fn>
[[nodiscard]] MedianCi medianNsPerCall(int windows, int callsPerWindow, const Fn& fn) {
    std::vector<double> perCall;
    perCall.reserve(static_cast<std::size_t>(windows));
    for (int w = 0; w < windows; ++w) {
        const double ns = timedNs([&]() {
            for (int i = 0; i < callsPerWindow; ++i) {
                fn();
            }
        });
        perCall.push_back(ns / static_cast<double>(callsPerWindow));
    }
    return medianWithCi(std::move(perCall));
}

/// The report row of a paired delta: subject, base, the median difference with its
/// 95 % interval, and the bound, in ns and in points of one core.
[[nodiscard]] inline std::string pairedRow(const char* label, const PairedResult& r, double boundNs,
                                           double blockBudgetNs) {
    const auto pts = [blockBudgetNs](double ns) { return (ns / blockBudgetNs) * 100.0; };
    std::ostringstream os;
    os << label << "\n"
       << "  estimator    : median of " << r.diff.n
       << " paired, interleaved differences (order alternating per pair)\n"
       << "  subject      : " << r.subjectMedianNs << " ns/block (median)\n"
       << "  base         : " << r.baseMedianNs << " ns/block (median)\n"
       << "  DELTA        : " << r.diff.median << " ns/block  (" << pts(r.diff.median)
       << " points)   <- THE CRITERION\n"
       << "  95 % interval: [" << r.diff.lo << ", " << r.diff.hi << "] ns\n"
       << "  bound        : " << boundNs << " ns/block  (" << pts(boundNs) << " points)\n"
       << "  headroom     : " << (boundNs - r.diff.median) << " ns";
    return os.str();
}

}  // namespace SeraphisTest::Perf
