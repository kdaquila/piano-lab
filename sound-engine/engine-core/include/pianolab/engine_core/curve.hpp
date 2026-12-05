#pragma once

#include <pianolab/engine_core/keys.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>

/// Curves: settings that vary along the keyboard, such as each key's hammer mass.
///
/// A curve is a few points, each a key and the value there. Between points the value follows a
/// smooth curve that never overshoots them: a monotone cubic (Fritsch and Carlson, "Monotone
/// piecewise cubic interpolation", SIAM J. Numer. Anal. 17(2), 1980, as SciPy's
/// `PchipInterpolator`) through the logarithms of the values, so equal steps are equal ratios, as
/// the ear hears them. Two points make a straight line on that log scale; points on neighbouring
/// keys make a step, such as the bass strings' jump where their winding starts. Below the first
/// point and above the last, the value stays level.
namespace pianolab::engine_core {

/// The most points a curve holds: one on every key, so a published string scale can be written
/// key by key.
inline constexpr std::size_t maxCurvePoints = keyCount;

/// One point of a curve: at key `note` (a MIDI note number), the curve is `value`. Written as a
/// pair, `{21, 11.0}`, as in the settings file.
struct CurvePoint {
    int note = lowestNote;
    double value = 1.0;

    constexpr CurvePoint() = default;
    constexpr CurvePoint(int atNote, double valueThere) noexcept
        : note(atNote), value(valueThere) {}

    friend constexpr bool operator==(const CurvePoint&, const CurvePoint&) = default;
};

/// A curve's points, in a fixed-size array so copying one never allocates. Whether they make a
/// valid curve (on the keyboard, in order, values in range) is checked by `curveProblem`, as
/// settings are checked by their field tables.
class Curve {
public:
    constexpr Curve() = default;

    /// The first `maxCurvePoints` of `points`.
    constexpr Curve(std::initializer_list<CurvePoint> points) noexcept
        : Curve(std::span(points.begin(), points.size())) {}

    /// The first `maxCurvePoints` of `points`.
    constexpr explicit Curve(std::span<const CurvePoint> points) noexcept
        : count(std::min(points.size(), maxCurvePoints)) {
        std::copy_n(points.begin(), count, all.begin());
    }

    /// The points, in the order given.
    [[nodiscard]] constexpr std::span<const CurvePoint> points() const noexcept {
        return std::span(all).first(count);
    }

    friend constexpr bool operator==(const Curve& a, const Curve& b) noexcept {
        return std::ranges::equal(a.points(), b.points());
    }

private:
    std::array<CurvePoint, maxCurvePoints> all{};
    std::size_t count = 0;
};

/// What's wrong with `curve` as a setting whose values lie in `min`-`max` (with `unit`), for
/// people, or nothing: no points, a key off the keyboard, keys out of order or repeated, a value
/// out of range (or NaN), or, when `integer`, a value that isn't a whole number. `min` must be
/// positive, as values are interpolated as logarithms.
[[nodiscard]] std::optional<std::string> curveProblem(const Curve& curve, double min, double max,
                                                      std::string_view unit, bool integer = false);

/// `curve`'s value at key `note`. The curve must be valid (see `curveProblem`).
[[nodiscard]] double curveAt(const Curve& curve, int note) noexcept;

/// The curve as people read it, e.g. "[[21, 11], [108, 3.5]]".
[[nodiscard]] std::string formatCurve(const Curve& curve);

} // namespace pianolab::engine_core
