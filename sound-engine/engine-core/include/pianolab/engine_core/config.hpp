#pragma once

#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/error.hpp>

#include <cmath>
#include <format>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

/// The configuration system's building blocks.
///
/// Each configuration is a plain struct whose default member values are the built-in settings.
/// Next to it, a table of `Field`s declares every setting once: its name, valid range, unit and
/// description. `validate` uses the table to turn any config into a `Valid` one, replacing bad
/// values with the built-in defaults and reporting each fix as an `Error`. Engine entry points
/// only accept `Valid` configs, so engine setup can't fail.
///
/// The same tables will drive loading user settings from files and showing them in the UI.
namespace pianolab::engine_core {

/// One numeric setting of the config struct `C`, whose value has type `V`: which member it is,
/// and what's valid for it.
template <typename C, typename V> struct Field {
    std::string_view name;        ///< the setting's name, e.g. "sampleRate"
    V C::* member;                ///< the struct member it describes
    V min;                        ///< smallest valid value (inclusive)
    V max;                        ///< largest valid value (inclusive)
    std::string_view unit;        ///< e.g. "Hz", "s", "samples"; empty when unitless
    std::string_view description; ///< one line for docs and the UI
};

/// One setting of the config struct `C` that varies along the keyboard: a `Curve` whose values
/// must lie in `min`-`max`. `min` must be positive, as curves are interpolated as logarithms.
template <typename C> struct CurveField {
    std::string_view name;        ///< the setting's name, e.g. "mass"
    Curve C::* member;            ///< the struct member it describes
    double min = 1.0;             ///< smallest valid value (inclusive), above 0
    double max = 1.0;             ///< largest valid value (inclusive)
    std::string_view unit;        ///< e.g. "g"; empty when unitless
    std::string_view description; ///< one line for docs and the UI
    /// The two settings it replaces, a value at A0 and one at C8 (e.g. "massLow" and
    /// "massHigh"), which a settings file written before curves may still hold; empty for a
    /// curve that replaces nothing.
    std::string_view replacesLow;
    std::string_view replacesHigh;
    /// True when its points must be whole numbers, such as a count of strings. Between points the
    /// curve still runs smoothly; whoever reads it rounds.
    bool integer = false;
};

template <typename T> class Valid;

namespace detail {
/// Wraps a value that has just been validated. Only validation code may call this; anything
/// else would defeat the guarantee `Valid` gives.
template <typename T> [[nodiscard]] Valid<T> makeValid(T value);
} // namespace detail

/// A configuration that has passed validation. Only `validate` functions (through
/// `detail::makeValid`) can create one, so a function taking `Valid<T>` knows every value is in
/// range without checking again.
///
/// A class rather than a plain struct on purpose: its private constructor is what makes the
/// guarantee hold.
template <typename T> class Valid {
public:
    /// The validated configuration.
    [[nodiscard]] const T& operator*() const noexcept { return value; }
    /// Access to the validated configuration's members.
    [[nodiscard]] const T* operator->() const noexcept { return &value; }

private:
    explicit Valid(T validated) : value(std::move(validated)) {}

    T value;

    friend Valid detail::makeValid<T>(T);
};

namespace detail {
template <typename T> Valid<T> makeValid(T value) {
    return Valid<T>(std::move(value));
}
} // namespace detail

/// The result of validation: always a usable configuration, plus an `Error` for every value
/// that had to be replaced. An empty `errors` list means the input was valid as given.
template <typename T> struct Validated {
    Valid<T> config;
    std::vector<Error> errors;
};

/// The part of a valid configuration selected by `member`. A part of a valid whole is valid,
/// because validating the whole validates each part.
template <typename P, typename W>
[[nodiscard]] Valid<P> validPart(const Valid<W>& whole, P W::* member) {
    return detail::makeValid((*whole).*member);
}

/// A setting's value as people read it: decimals like 0.0005 or 48000 rather than 5e-04, with
/// scientific notation only for very small or large numbers (e.g. 1e-05).
template <typename V> [[nodiscard]] std::string formatValue(V value) {
    if constexpr (std::is_floating_point_v<V>) {
        return std::format("{:g}", value);
    } else {
        return std::format("{}", value);
    }
}

/// Whether `value` is valid for `field`: within its range, and not NaN.
template <typename C, typename V> [[nodiscard]] bool inRange(const Field<C, V>& field, V value) {
    if constexpr (std::is_floating_point_v<V>) {
        if (std::isnan(value)) {
            return false;
        }
    }
    return value >= field.min && value <= field.max;
}

/// The unit of `field` as it follows a value in messages: " Hz", or nothing when unitless.
template <typename C, typename V> [[nodiscard]] std::string unitSuffix(const Field<C, V>& field) {
    return field.unit.empty() ? std::string{} : std::format(" {}", field.unit);
}

/// Says that `value` doesn't fit `field`, naming it as `prefix` + its name, e.g.
/// "string.gain: 2 is outside 0-1". `value` may be of another type than the field's, for values
/// that couldn't be converted (e.g. a number too large for a count).
template <typename C, typename V, typename X>
[[nodiscard]] std::string outOfRangeMessage(std::string_view prefix, const Field<C, V>& field,
                                            X value) {
    const std::string unit = unitSuffix(field);
    return std::format("{}{}: {}{} is outside {}-{}{}", prefix, field.name, formatValue(value),
                       unit, formatValue(field.min), formatValue(field.max), unit);
}

/// Checks one field of `config`: a value outside the field's range (or NaN) is replaced with
/// the value from `defaults`, and an `Error` naming `prefix` + the field is added to `errors`.
template <typename C, typename V>
void checkField(C& config, const C& defaults, std::string_view prefix, const Field<C, V>& field,
                std::vector<Error>& errors) {
    V& value = config.*field.member;
    if (inRange(field, value)) {
        return;
    }
    const V fallback = defaults.*field.member;
    errors.push_back(
        Error{std::format("{}; using the default {}{}", outOfRangeMessage(prefix, field, value),
                          formatValue(fallback), unitSuffix(field))});
    value = fallback;
}

/// See the `Field` overload: a curve that isn't valid (see `curveProblem`) is replaced whole.
template <typename C>
void checkField(C& config, const C& defaults, std::string_view prefix, const CurveField<C>& field,
                std::vector<Error>& errors) {
    Curve& curve = config.*field.member;
    const auto problem = curveProblem(curve, field.min, field.max, field.unit, field.integer);
    if (!problem) {
        return;
    }
    const Curve& fallback = defaults.*field.member;
    errors.push_back(Error{std::format("{}{}: {}; using the default {}", prefix, field.name,
                                       *problem, formatCurve(fallback))});
    curve = fallback;
}

/// Checks every field in `fields` (a tuple of `Field`s for config struct `C`) and returns `config`
/// with bad values replaced by the built-in defaults. Each replacement is added to `errors`.
template <typename C, typename... Fs>
[[nodiscard]] C checkFields(C config, std::string_view prefix, const std::tuple<Fs...>& fields,
                            std::vector<Error>& errors) {
    const C defaults{};
    std::apply(
        [&](const auto&... field) { (checkField(config, defaults, prefix, field, errors), ...); },
        fields);
    return config;
}

} // namespace pianolab::engine_core
