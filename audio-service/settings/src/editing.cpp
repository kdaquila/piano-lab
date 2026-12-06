// Settings by name: their descriptions, their values, and changing them, all through the field
// tables.

#include "sections.hpp"

#include <pianolab/engine_core/config.hpp>
#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/error.hpp>
#include <pianolab/engine_core/keys.hpp>
#include <pianolab/models/soundboard.hpp>
#include <pianolab/models/string_key.hpp>
#include <pianolab/models/string_scales.hpp>
#include <pianolab/settings/settings.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <expected>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace pianolab::settings {

using engine_core::Error;
using engine_core::Field;

namespace {

/// A setting's full name, e.g. "string.gain" for `gain` in section `string`.
std::string fullName(const detail::Section& section, std::string_view name) {
    return std::format("{}.{}", section.name, name);
}

/// How `field` is described for the web API; `defaults` holds the built-in values.
template <typename C, typename V>
SettingInfo describe(const detail::Section& section, const Field<C, V>& field, const C& defaults) {
    return {.name = fullName(section, field.name),
            .kind = Kind::Number,
            .min = static_cast<double>(field.min),
            .max = static_cast<double>(field.max),
            .unit = std::string(field.unit),
            .description = std::string(field.description),
            .defaultValue = static_cast<double>(defaults.*field.member),
            .integer = std::is_integral_v<V>,
            .restartsDevices = section.devices,
            .replaces = {}};
}

/// A curve as a value.
CurvePoints pointsOf(const engine_core::Curve& curve) {
    CurvePoints points;
    for (const auto& point : curve.points()) {
        points.push_back({static_cast<double>(point.note), point.value});
    }
    return points;
}

/// See the `Field` overload.
template <typename C>
SettingInfo describe(const detail::Section& section, const engine_core::CurveField<C>& field,
                     const C& defaults) {
    std::vector<std::string> replaces;
    if (!field.replacesLow.empty()) {
        replaces = {fullName(section, field.replacesLow), fullName(section, field.replacesHigh)};
    }
    return {.name = fullName(section, field.name),
            .kind = Kind::Curve,
            .min = field.min,
            .max = field.max,
            .unit = std::string(field.unit),
            .description = std::string(field.description),
            .defaultValue = pointsOf(defaults.*field.member),
            .integer = field.integer,
            .restartsDevices = section.devices,
            .replaces = std::move(replaces)};
}

/// See the `Field` overload.
template <typename C>
SettingInfo describe(const detail::Section& section, const TextField<C>& field, const C& defaults) {
    return {.name = fullName(section, field.name),
            .kind = Kind::Text,
            .min = std::nullopt,
            .max = std::nullopt,
            .unit = {},
            .description = std::string(field.description),
            .defaultValue = defaults.*field.member,
            .integer = false,
            .restartsDevices = section.devices,
            .replaces = {}};
}

/// See the `Field` overload.
template <typename C>
SettingInfo describe(const detail::Section& section, const TextListField<C>& field,
                     const C& defaults) {
    return {.name = fullName(section, field.name),
            .kind = Kind::TextList,
            .min = std::nullopt,
            .max = std::nullopt,
            .unit = {},
            .description = std::string(field.description),
            .defaultValue = defaults.*field.member,
            .integer = false,
            .restartsDevices = section.devices,
            .replaces = {}};
}

/// The value of the setting `field` describes, in `config`.
template <typename C, typename V> Value valueOf(const Field<C, V>& field, const C& config) {
    return static_cast<double>(config.*field.member);
}

/// See the `Field` overload.
template <typename C> Value valueOf(const engine_core::CurveField<C>& field, const C& config) {
    return pointsOf(config.*field.member);
}

/// See the `Field` overload.
template <typename C> Value valueOf(const TextField<C>& field, const C& config) {
    return config.*field.member;
}

/// See the `Field` overload.
template <typename C> Value valueOf(const TextListField<C>& field, const C& config) {
    return config.*field.member;
}

/// What kind of value `value` is, as people would say it.
std::string_view kindOf(const Value& value) {
    switch (value.index()) {
    case 0:
        return "a number";
    case 1:
        return "text";
    case 2:
        return "a list";
    default:
        return "a curve";
    }
}

/// The problem with setting `name` to `value`, when it isn't what was `expected`.
Error wrongKind(std::string_view name, std::string_view expected, const Value& value) {
    return Error{std::format("{}: expected {}, found {}", name, expected, kindOf(value))};
}

/// Sets the setting `field` describes in `config` to `value`, or returns why it can't be: the
/// wrong kind of value, not a whole number for a count, or out of range. `config` is only
/// changed when the value is valid.
template <typename C, typename V>
std::optional<Error> setValue(const detail::Section& section, const Field<C, V>& field,
                              const Value& value, C& config) {
    const std::string prefix = std::format("{}.", section.name);
    const std::string name = prefix + std::string(field.name);
    const auto* number = std::get_if<double>(&value);
    if constexpr (std::is_integral_v<V>) {
        static_assert(std::is_unsigned_v<V>, "counts are never negative");
        constexpr std::string_view expected = "a whole number, 0 or more";
        if (number == nullptr) {
            return wrongKind(name, expected, value);
        }
        if (!std::isfinite(*number) || std::trunc(*number) != *number || *number < 0.0) {
            return Error{std::format("{}: expected {}, found {}", name, expected,
                                     engine_core::formatValue(*number))};
        }
        // Checked as a number first: one too large for `V` can't be converted.
        if (*number > static_cast<double>(field.max)) {
            return Error{engine_core::outOfRangeMessage(prefix, field, *number)};
        }
        const auto count = static_cast<V>(*number);
        if (!engine_core::inRange(field, count)) {
            return Error{engine_core::outOfRangeMessage(prefix, field, count)};
        }
        config.*field.member = count;
    } else {
        if (number == nullptr) {
            return wrongKind(name, "a number", value);
        }
        if (!engine_core::inRange(field, *number)) {
            return Error{engine_core::outOfRangeMessage(prefix, field, *number)};
        }
        config.*field.member = *number;
    }
    return std::nullopt;
}

/// See the `Field` overload: the points must make a valid curve (see
/// `engine_core::curveProblem`), each key a whole number.
template <typename C>
std::optional<Error> setValue(const detail::Section& section,
                              const engine_core::CurveField<C>& field, const Value& value,
                              C& config) {
    const std::string name = fullName(section, field.name);
    const auto* points = std::get_if<CurvePoints>(&value);
    // An empty list reads as a list of names: it's a curve with no points.
    const auto* list = std::get_if<std::vector<std::string>>(&value);
    if (points == nullptr && (list == nullptr || !list->empty())) {
        return wrongKind(name, "a curve, a list of [key, value] points", value);
    }
    if (points != nullptr && points->size() > engine_core::maxCurvePoints) {
        return Error{std::format("{}: more than {} points", name, engine_core::maxCurvePoints)};
    }
    std::vector<engine_core::CurvePoint> read;
    for (std::size_t i = 0; points != nullptr && i < points->size(); ++i) {
        const auto& pair = (*points)[i];
        if (pair.size() != 2) {
            return Error{std::format("{}: point {} isn't a [key, value] pair", name, i + 1)};
        }
        const double key = pair[0];
        const double at = pair[1];
        // Checked as a number first: one off the keyboard may not fit an int.
        if (std::trunc(key) != key) {
            return Error{std::format("{}: point {} is at key {}, not a whole key", name, i + 1,
                                     engine_core::formatValue(key))};
        }
        if (key < engine_core::lowestNote || key > engine_core::highestNote) {
            return Error{std::format("{}: point {} is at key {}, off the keyboard ({}-{})", name,
                                     i + 1, engine_core::formatValue(key), engine_core::lowestNote,
                                     engine_core::highestNote)};
        }
        read.emplace_back(static_cast<int>(key), at);
    }
    const engine_core::Curve curve(read);
    if (auto problem =
            engine_core::curveProblem(curve, field.min, field.max, field.unit, field.integer)) {
        return Error{std::format("{}: {}", name, *problem)};
    }
    config.*field.member = curve;
    return std::nullopt;
}

/// See the `Field` overload.
template <typename C>
std::optional<Error> setValue(const detail::Section& section, const TextField<C>& field,
                              const Value& value, C& config) {
    const auto* text = std::get_if<std::string>(&value);
    if (text == nullptr) {
        return wrongKind(fullName(section, field.name), "text", value);
    }
    config.*field.member = *text;
    return std::nullopt;
}

/// See the `Field` overload.
template <typename C>
std::optional<Error> setValue(const detail::Section& section, const TextListField<C>& field,
                              const Value& value, C& config) {
    const auto* list = std::get_if<std::vector<std::string>>(&value);
    if (list == nullptr) {
        return wrongKind(fullName(section, field.name), "a list of names", value);
    }
    config.*field.member = *list;
    return std::nullopt;
}

} // namespace

std::vector<SettingInfo> describeSettings() {
    std::vector<SettingInfo> infos;
    const Settings defaults;
    detail::forEachSection(defaults, [&](const detail::Section& section, const auto& part,
                                         const auto& fields) {
        std::apply(
            [&](const auto&... field) { (infos.push_back(describe(section, field, part)), ...); },
            fields);
    });
    return infos;
}

std::vector<SectionInfo> describeSections() {
    std::vector<SectionInfo> infos;
    const Settings defaults;
    detail::forEachSection(defaults, [&](const detail::Section& section, const auto& /*part*/,
                                         const auto& /*fields*/) {
        std::vector<RetiredSetting> retired;
        retired.reserve(section.retired.size());
        for (const auto& old : section.retired) {
            retired.push_back({.name = std::string(old.name), .reason = std::string(old.reason)});
        }
        infos.push_back({.name = std::string(section.name),
                         .about = std::string(section.about),
                         .devices = section.devices,
                         .notSettable = std::string(section.notSettable),
                         .notSettableReason = std::string(section.notSettableReason),
                         .retired = std::move(retired)});
    });
    return infos;
}

std::vector<PresetInfo> describePresets() {
    // The settings a piano's design sets: every one of its strings' design and all its board's,
    // so a preset never leaves part of another piano behind.
    constexpr std::array designSettings{"string.length",        "string.coreDiameter",
                                        "string.woundStrings",  "string.windingDiameter",
                                        "string.youngsModulus", "string.strings"};
    std::vector<PresetInfo> presets;
    for (const auto& design : models::pianoDesigns) {
        const models::StringScale& scale = *design.strings;
        Settings settings;
        settings.piano.soundboard = design.board;
        models::StringConfig& string = settings.piano.string;
        string.length = models::lengthCurve(scale);
        string.coreDiameter = models::coreCurve(scale);
        string.woundStrings = scale.woundStrings;
        string.windingDiameter = models::windingCurve(scale);
        string.youngsModulus = models::StringConfig{}.youngsModulus;
        string.strings = models::stringsCurve(scale);
        const Values all = valuesOf(settings);
        Values values;
        for (const std::string_view name : designSettings) {
            values.emplace(name, all.at(std::string(name)));
        }
        for (const auto& [name, value] : all) {
            if (name.starts_with("soundboard.")) {
                values.emplace(name, value);
            }
        }
        presets.push_back({.name = std::string(scale.name),
                           .title = std::string(scale.title),
                           .about = std::string(scale.source),
                           .values = std::move(values)});
    }
    return presets;
}

Values valuesOf(const Settings& settings) {
    Values values;
    detail::forEachSection(
        settings, [&](const detail::Section& section, const auto& part, const auto& fields) {
            std::apply(
                [&](const auto&... field) {
                    ((values[fullName(section, field.name)] = valueOf(field, part)), ...);
                },
                fields);
        });
    return values;
}

std::expected<Settings, std::vector<Error>> withChanges(const Settings& current,
                                                        const Values& changes) {
    Settings changed = current;
    std::vector<Error> errors;
    std::size_t known = 0;
    detail::forEachSection(
        changed, [&](const detail::Section& section, auto& part, const auto& fields) {
            const auto apply = [&](const auto& field) {
                const auto change = changes.find(fullName(section, field.name));
                if (change == changes.end()) {
                    return;
                }
                ++known;
                if (auto problem = setValue(section, field, change->second, part)) {
                    errors.push_back(std::move(*problem));
                }
            };
            std::apply([&](const auto&... field) { (apply(field), ...); }, fields);
        });
    if (known != changes.size()) {
        const Values all = valuesOf(current);
        for (const auto& [name, value] : changes) {
            if (!all.contains(name)) {
                errors.push_back(Error{std::format("unknown setting '{}'", name)});
            }
        }
    }
    if (!errors.empty()) {
        return std::unexpected(std::move(errors));
    }
    return changed;
}

} // namespace pianolab::settings
