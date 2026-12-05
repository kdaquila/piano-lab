#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/keys.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace pianolab::engine_core {

std::optional<std::string> curveProblem(const Curve& curve, double min, double max,
                                        std::string_view unit, bool integer) {
    const auto points = curve.points();
    if (points.empty()) {
        return "a curve needs at least one point";
    }
    const std::string suffix = unit.empty() ? std::string{} : std::format(" {}", unit);
    for (std::size_t i = 0; i < points.size(); ++i) {
        const CurvePoint& point = points[i];
        if (!keyIndex(point.note)) {
            return std::format("point {} is at key {}, off the keyboard ({}-{})", i + 1, point.note,
                               lowestNote, highestNote);
        }
        if (i > 0 && point.note <= points[i - 1].note) {
            return std::format("point {} is at key {}, not after point {}'s key {}", i + 1,
                               point.note, i, points[i - 1].note);
        }
        // Written so that NaN fails too: it compares false with everything.
        if (std::isnan(point.value) || point.value < min || point.value > max) {
            return std::format("point {}'s value {}{} is outside {}-{}{}", i + 1,
                               formatValue(point.value), suffix, formatValue(min), formatValue(max),
                               suffix);
        }
        if (integer && point.value != std::round(point.value)) {
            return std::format("point {}'s value {}{} isn't a whole number", i + 1,
                               formatValue(point.value), suffix);
        }
    }
    return std::nullopt;
}

namespace {

/// -1, 0 or 1, as `x` is negative, zero or positive.
double sign(double x) noexcept {
    return static_cast<double>((x > 0.0) - (x < 0.0));
}

} // namespace

double curveAt(const Curve& curve, int note) noexcept {
    const auto points = curve.points();
    if (points.empty()) {
        return 1.0;
    }
    if (note <= points.front().note) {
        return points.front().value;
    }
    if (note >= points.back().note) {
        return points.back().value;
    }
    const std::size_t n = points.size();

    // Fritsch-Carlson through (note, log value), as SciPy's PchipInterpolator: each segment's
    // slope, then a slope at each point that keeps every segment monotone.
    std::array<double, maxCurvePoints> h{};     // each segment's width, in keys
    std::array<double, maxCurvePoints> slope{}; // each segment's slope
    for (std::size_t k = 0; k + 1 < n; ++k) {
        h.at(k) = points[k + 1].note - points[k].note;
        slope.at(k) = (std::log(points[k + 1].value) - std::log(points[k].value)) / h.at(k);
    }
    std::array<double, maxCurvePoints> d{}; // the curve's slope at each point
    if (n == 2) {
        d.at(0) = slope.at(0);
        d.at(1) = slope.at(0);
    } else {
        for (std::size_t k = 1; k + 1 < n; ++k) {
            const double before = slope.at(k - 1);
            const double after = slope.at(k);
            if (sign(before) * sign(after) <= 0.0) {
                d.at(k) = 0.0; // a peak, a dip or a flat: level there, so it can't overshoot
            } else {
                // A weighted harmonic mean of the slopes either side.
                const double w1 = (2.0 * h.at(k)) + h.at(k - 1);
                const double w2 = h.at(k) + (2.0 * h.at(k - 1));
                d.at(k) = (w1 + w2) / ((w1 / before) + (w2 / after));
            }
        }
        // The ends: a three-point estimate, kept monotone.
        const auto end = [&](double h0, double h1, double s0, double s1) {
            double slopeAt = (((2.0 * h0) + h1) * s0 - (h0 * s1)) / (h0 + h1);
            if (sign(slopeAt) != sign(s0)) {
                slopeAt = 0.0;
            } else if (sign(s0) != sign(s1) && std::abs(slopeAt) > std::abs(3.0 * s0)) {
                slopeAt = 3.0 * s0;
            }
            return slopeAt;
        };
        d.at(0) = end(h.at(0), h.at(1), slope.at(0), slope.at(1));
        d.at(n - 1) = end(h.at(n - 2), h.at(n - 3), slope.at(n - 2), slope.at(n - 3));
    }

    // The segment holding `note`, and the cubic Hermite through its ends. On a point, its own
    // value exactly.
    std::size_t k = 0;
    while (points[k + 1].note < note) {
        ++k;
    }
    if (points[k + 1].note == note) {
        return points[k + 1].value;
    }
    const double width = h.at(k);
    const double t = (note - points[k].note) / width;
    const double y0 = std::log(points[k].value);
    const double y1 = std::log(points[k + 1].value);
    const double t2 = t * t;
    const double t3 = t2 * t;
    const double logValue = (((2.0 * t3) - (3.0 * t2) + 1.0) * y0) +
                            ((t3 - (2.0 * t2) + t) * width * d.at(k)) +
                            (((-2.0 * t3) + (3.0 * t2)) * y1) + ((t3 - t2) * width * d.at(k + 1));
    return std::exp(logValue);
}

std::string formatCurve(const Curve& curve) {
    std::string text = "[";
    for (const CurvePoint& point : curve.points()) {
        text += std::format("{}[{}, {}]", text.size() > 1 ? ", " : "", point.note,
                            formatValue(point.value));
    }
    return text + "]";
}

} // namespace pianolab::engine_core
