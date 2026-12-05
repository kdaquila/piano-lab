#pragma once

#include <pianolab/engine_core/curve.hpp>
#include <pianolab/engine_core/keys.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

/// String scales: each key's string as a piano maker designs it (its speaking length, its steel
/// core, and the copper winding on the bass strings), for whole pianos from published sources.
/// The concert grand is the built-in scale; each scale is also a preset that sets every string
/// curve at once (see `settings::describePresets` in the audio service).
///
/// Each scale lists every key from A0 to C8. Where a source leaves keys out, the scale continues
/// its trend, as its `source` says. The numbers were read from the sources by a script and are
/// written here as data; docs/plan/milestone-4.md (step 4.3) says how each was read and checked.
namespace pianolab::models {

/// One key's string, as designed.
struct StringDesign {
    double lengthMm = 0.0;  ///< speaking length, millimetres
    double coreMm = 0.0;    ///< steel core (the whole wire on a plain string), millimetres
    double windingMm = 0.0; ///< copper winding wire, millimetres; 0 on a plain string
};

/// A whole piano's strings.
struct StringScale {
    std::string_view name;   ///< e.g. "concertGrand", for the web API
    std::string_view title;  ///< e.g. "Concert grand (Steinway D)", for people
    std::string_view source; ///< where it comes from, cited
    /// How many keys from A0 up have wound strings: the bass, up to its break.
    std::size_t woundStrings = 0;
    /// How many keys from A0 up have one string each, and how many above them have two. Every key
    /// above those has three.
    std::size_t singleStrings = 0;
    std::size_t doubleStrings = 0;
    std::array<StringDesign, engine_core::keyCount> keys{};
};

// Concert grand: Chabassier and Duruflé's scale gives each wound string as one equivalent string
// of a denser material. Here each is a steel core of that diameter, which keeps its stiffness,
// wound with as much copper as brings its weight per metre to theirs. Their plain strings F2 to
// G#2 have densities a little off steel's (7589 to 7887 kg/m³, fitting artefacts): here they're
// steel, which moves their tension by under 3%.
//
// Smaller grand and upright: read from the published figure's vector drawing. The Steinway's
// wires land on standard piano-wire sizes and its windings on round sizes. The Nyström's wire at
// F3 (1.58 mm, between 1.13 mm wires) is as the figure draws it.
//
// How many strings each key has (step 5.2): Chabassier and Duruflé model one string a key, so the
// concert grand's 8 single and 5 double are Steinway's own count as piano technicians relay it,
// which gives the D's 243 strings; no primary source at hand confirms it. The smaller grand's 8
// and 12 and the upright's 14 and 18 are counted from the markers of Bogucki, Włodarczyk and
// Nurowski's Fig. 4a, which give the B the 236 strings their text says.

// The keys are rows of {length, core, winding}: designated initializers on each would bury the
// numbers, which are data read from the sources.
// NOLINTBEGIN(modernize-use-designated-initializers)
inline constexpr StringScale concertGrandScale{
    .name = "concertGrand",
    .title = "Concert grand (Steinway D)",
    .source = "Chabassier and Duruflé, Physical parameters for piano modeling, INRIA RT-0425, "
              "2012, appendix A: fitted through six strings measured on a Steinway D; A0 to B0 and "
              "C8 continue its trends",
    .woundStrings = 20,
    .singleStrings = 8,
    .doubleStrings = 5,
    .keys = {{
        {2009.0, 1.323, 1.582}, {2013.0, 1.392, 1.523}, {2012.0, 1.445, 1.452},
        {2007.0, 1.48, 1.37},   {1997.0, 1.505, 1.285}, {1981.0, 1.506, 1.19},
        {1965.0, 1.492, 1.088}, {1938.0, 1.46, 0.99},   {1911.0, 1.419, 0.893},
        {1879.0, 1.37, 0.802},  {1842.0, 1.316, 0.719}, {1805.0, 1.262, 0.642},
        {1762.0, 1.207, 0.576}, {1709.0, 1.148, 0.519}, {1655.0, 1.096, 0.47},
        {1602.0, 1.051, 0.428}, {1548.0, 1.012, 0.392}, {1495.0, 0.982, 0.362},
        {1442.0, 0.96, 0.337},  {1378.0, 0.937, 0.321}, {1837.0, 1.117, 0.0},
        {1757.0, 1.108, 0.0},   {1660.0, 1.091, 0.0},   {1591.0, 1.095, 0.0},
        {1482.0, 1.071, 0.0},   {1403.0, 1.067, 0.0},   {1329.0, 1.065, 0.0},
        {1259.0, 1.063, 0.0},   {1192.0, 1.061, 0.0},   {1129.0, 1.059, 0.0},
        {1070.0, 1.057, 0.0},   {1013.0, 1.053, 0.0},   {960.0, 1.049, 0.0},
        {909.0, 1.045, 0.0},    {861.0, 1.039, 0.0},    {816.0, 1.033, 0.0},
        {773.0, 1.027, 0.0},    {732.0, 1.02, 0.0},     {694.0, 1.013, 0.0},
        {657.0, 1.006, 0.0},    {622.0, 0.999, 0.0},    {590.0, 0.991, 0.0},
        {559.0, 0.984, 0.0},    {529.0, 0.977, 0.0},    {501.0, 0.97, 0.0},
        {475.0, 0.964, 0.0},    {450.0, 0.958, 0.0},    {426.0, 0.952, 0.0},
        {404.0, 0.947, 0.0},    {383.0, 0.941, 0.0},    {363.0, 0.937, 0.0},
        {344.0, 0.932, 0.0},    {326.0, 0.928, 0.0},    {308.0, 0.924, 0.0},
        {292.0, 0.921, 0.0},    {277.0, 0.917, 0.0},    {262.0, 0.914, 0.0},
        {249.0, 0.91, 0.0},     {236.0, 0.907, 0.0},    {223.0, 0.904, 0.0},
        {211.0, 0.901, 0.0},    {200.0, 0.898, 0.0},    {190.0, 0.894, 0.0},
        {180.0, 0.891, 0.0},    {171.0, 0.887, 0.0},    {162.0, 0.883, 0.0},
        {153.0, 0.879, 0.0},    {145.0, 0.875, 0.0},    {138.0, 0.87, 0.0},
        {130.0, 0.866, 0.0},    {124.0, 0.86, 0.0},     {117.0, 0.855, 0.0},
        {111.0, 0.85, 0.0},     {105.0, 0.844, 0.0},    {100.0, 0.837, 0.0},
        {95.0, 0.831, 0.0},     {90.0, 0.824, 0.0},     {85.0, 0.817, 0.0},
        {81.0, 0.81, 0.0},      {76.0, 0.802, 0.0},     {72.0, 0.795, 0.0},
        {69.0, 0.787, 0.0},     {65.0, 0.778, 0.0},     {62.0, 0.77, 0.0},
        {58.0, 0.761, 0.0},     {55.0, 0.752, 0.0},     {52.0, 0.743, 0.0},
        {49.0, 0.734, 0.0},
    }},
};

inline constexpr StringScale smallerGrandScale{
    .name = "smallerGrand",
    .title = "Smaller grand (Steinway B)",
    .source = "Bogucki, Włodarczyk and Nurowski, Archives of Acoustics 50(3), 2025, Fig. 4, from "
              "Steinway's service manual (Matthias, 1990)",
    .woundStrings = 20,
    .singleStrings = 8,
    .doubleStrings = 12,
    .keys = {{
        {1506.0, 1.6, 2.15},  {1491.0, 1.5, 2.0},    {1473.0, 1.4, 1.95},  {1450.0, 1.4, 1.85},
        {1427.0, 1.3, 1.85},  {1410.0, 1.3, 1.7},    {1387.0, 1.3, 1.6},   {1361.0, 1.225, 1.5},
        {1335.0, 1.075, 1.2}, {1307.0, 1.075, 1.1},  {1283.0, 1.025, 1.0}, {1255.0, 1.025, 0.95},
        {1231.0, 1.025, 0.9}, {1200.0, 1.0, 0.85},   {1170.0, 1.0, 0.8},   {1138.0, 1.0, 0.75},
        {1111.0, 0.975, 0.7}, {1081.0, 0.975, 0.65}, {1052.0, 0.95, 0.6},  {1027.0, 0.95, 0.55},
        {1472.0, 1.125, 0.0}, {1441.0, 1.125, 0.0},  {1415.0, 1.075, 0.0}, {1381.0, 1.075, 0.0},
        {1340.0, 1.075, 0.0}, {1308.0, 1.075, 0.0},  {1275.0, 1.075, 0.0}, {1215.0, 1.025, 0.0},
        {1161.0, 1.025, 0.0}, {1111.0, 1.025, 0.0},  {1060.0, 1.025, 0.0}, {1001.0, 1.025, 0.0},
        {959.0, 1.025, 0.0},  {908.0, 1.025, 0.0},   {862.0, 1.025, 0.0},  {817.0, 0.975, 0.0},
        {776.0, 0.975, 0.0},  {735.0, 0.975, 0.0},   {679.0, 0.975, 0.0},  {657.0, 0.975, 0.0},
        {622.0, 0.975, 0.0},  {589.0, 0.975, 0.0},   {559.0, 0.975, 0.0},  {527.0, 0.975, 0.0},
        {498.0, 0.975, 0.0},  {473.0, 0.975, 0.0},   {448.0, 0.975, 0.0},  {427.0, 0.95, 0.0},
        {403.0, 0.95, 0.0},   {384.0, 0.95, 0.0},    {365.0, 0.95, 0.0},   {337.0, 0.95, 0.0},
        {322.0, 0.925, 0.0},  {311.0, 0.925, 0.0},   {298.0, 0.925, 0.0},  {286.0, 0.925, 0.0},
        {272.0, 0.925, 0.0},  {256.0, 0.925, 0.0},   {242.0, 0.9, 0.0},    {230.0, 0.9, 0.0},
        {219.0, 0.9, 0.0},    {206.0, 0.9, 0.0},     {197.0, 0.9, 0.0},    {188.0, 0.9, 0.0},
        {178.0, 0.875, 0.0},  {168.0, 0.875, 0.0},   {159.0, 0.875, 0.0},  {151.0, 0.875, 0.0},
        {140.0, 0.875, 0.0},  {133.0, 0.875, 0.0},   {126.0, 0.85, 0.0},   {122.0, 0.85, 0.0},
        {114.0, 0.85, 0.0},   {108.0, 0.85, 0.0},    {101.0, 0.825, 0.0},  {94.0, 0.825, 0.0},
        {89.0, 0.825, 0.0},   {84.0, 0.825, 0.0},    {80.0, 0.8, 0.0},     {74.0, 0.8, 0.0},
        {71.0, 0.8, 0.0},     {67.0, 0.8, 0.0},      {64.0, 0.775, 0.0},   {60.0, 0.775, 0.0},
        {57.0, 0.775, 0.0},   {54.0, 0.775, 0.0},    {51.0, 0.775, 0.0},   {49.0, 0.775, 0.0},
    }},
};

inline constexpr StringScale uprightScale{
    .name = "upright",
    .title = "Upright (Nyström)",
    .source = "Bogucki, Włodarczyk and Nurowski, Archives of Acoustics 50(3), 2025, Fig. 4: "
              "measured on a Nyström upright; A7 to C8 continue its trend",
    .woundStrings = 32,
    .singleStrings = 14,
    .doubleStrings = 18,
    .keys = {{
        {1165.0, 1.43, 2.423},  {1154.0, 1.42, 2.328},  {1141.0, 1.43, 2.196},
        {1128.0, 1.43, 1.915},  {1116.0, 1.217, 1.868}, {1104.0, 1.219, 1.652},
        {1092.0, 1.219, 1.544}, {1080.0, 1.219, 1.437}, {1068.0, 1.219, 1.344},
        {1056.0, 1.3, 1.242},   {1044.0, 1.313, 1.162}, {1033.0, 1.3, 1.113},
        {1020.0, 1.308, 1.068}, {1010.0, 1.296, 1.048}, {1000.0, 1.244, 0.943},
        {986.0, 1.213, 0.866},  {975.0, 1.246, 0.785},  {963.0, 1.18, 0.732},
        {950.0, 1.184, 0.63},   {938.0, 1.07, 0.585},   {926.0, 1.065, 0.579},
        {915.0, 1.07, 0.515},   {903.0, 1.035, 0.468},  {891.0, 1.03, 0.375},
        {881.0, 0.921, 0.38},   {868.0, 0.915, 0.388},  {861.0, 0.911, 0.39},
        {858.0, 0.904, 0.393},  {850.0, 0.909, 0.391},  {843.0, 0.907, 0.342},
        {834.0, 0.905, 0.343},  {825.0, 0.905, 0.338},  {819.0, 1.58, 0.0},
        {803.0, 1.125, 0.0},    {793.0, 1.125, 0.0},    {779.0, 1.125, 0.0},
        {762.0, 1.125, 0.0},    {743.0, 1.05, 0.0},     {723.0, 1.05, 0.0},
        {702.0, 1.023, 0.0},    {680.0, 1.023, 0.0},    {653.0, 1.003, 0.0},
        {635.0, 1.003, 0.0},    {590.0, 1.003, 0.0},    {549.0, 1.003, 0.0},
        {504.0, 0.972, 0.0},    {467.0, 0.972, 0.0},    {432.0, 0.972, 0.0},
        {405.0, 0.972, 0.0},    {378.0, 0.953, 0.0},    {358.0, 0.953, 0.0},
        {340.0, 0.953, 0.0},    {324.0, 0.953, 0.0},    {305.0, 0.921, 0.0},
        {290.0, 0.921, 0.0},    {276.0, 0.921, 0.0},    {263.0, 0.921, 0.0},
        {251.0, 0.903, 0.0},    {239.0, 0.903, 0.0},    {228.0, 0.903, 0.0},
        {220.0, 0.903, 0.0},    {205.0, 0.868, 0.0},    {196.0, 0.868, 0.0},
        {187.0, 0.868, 0.0},    {178.0, 0.868, 0.0},    {169.0, 0.853, 0.0},
        {160.0, 0.853, 0.0},    {153.0, 0.853, 0.0},    {144.0, 0.853, 0.0},
        {137.0, 0.853, 0.0},    {130.0, 0.853, 0.0},    {124.0, 0.825, 0.0},
        {118.0, 0.825, 0.0},    {112.0, 0.825, 0.0},    {106.0, 0.825, 0.0},
        {101.0, 0.825, 0.0},    {97.0, 0.825, 0.0},     {91.0, 0.803, 0.0},
        {87.0, 0.803, 0.0},     {83.0, 0.803, 0.0},     {80.0, 0.803, 0.0},
        {75.0, 0.773, 0.0},     {72.0, 0.773, 0.0},     {67.0, 0.773, 0.0},
        {65.0, 0.773, 0.0},     {61.0, 0.759, 0.0},     {58.0, 0.752, 0.0},
        {55.0, 0.745, 0.0},
    }},
};
// NOLINTEND(modernize-use-designated-initializers)

/// Every scale, the built-in one first.
inline constexpr std::array stringScales{concertGrandScale, smallerGrandScale, uprightScale};

/// A curve through one value of every key of `scale`, from A0 up to (not including) key index
/// `end`: one point a key, except that a run of equal values keeps only its ends, which the curve
/// already holds level between.
template <typename Member>
[[nodiscard]] constexpr engine_core::Curve scaleCurve(const StringScale& scale, Member member,
                                                      std::size_t end = engine_core::keyCount) {
    std::array<engine_core::CurvePoint, engine_core::keyCount> points{};
    std::size_t count = 0;
    for (std::size_t i = 0; i < end; ++i) {
        const double value = scale.keys.at(i).*member;
        const bool sameAsBefore = i > 0 && scale.keys.at(i - 1).*member == value;
        const bool sameAsAfter = i + 1 < end && scale.keys.at(i + 1).*member == value;
        if (sameAsBefore && sameAsAfter) {
            continue;
        }
        points.at(count++) = {engine_core::lowestNote + static_cast<int>(i), value};
    }
    return engine_core::Curve(std::span(points).first(count));
}

/// `scale`'s lengths, cores and windings as curves. The winding's runs over the wound strings
/// only; with none wound, it's a single point (unused).
[[nodiscard]] constexpr engine_core::Curve lengthCurve(const StringScale& scale) {
    return scaleCurve(scale, &StringDesign::lengthMm);
}
[[nodiscard]] constexpr engine_core::Curve coreCurve(const StringScale& scale) {
    return scaleCurve(scale, &StringDesign::coreMm);
}
[[nodiscard]] constexpr engine_core::Curve windingCurve(const StringScale& scale) {
    if (scale.woundStrings == 0) {
        return {{engine_core::lowestNote, 1.0}};
    }
    return scaleCurve(scale, &StringDesign::windingMm, scale.woundStrings);
}

/// How many strings each of `scale`'s keys has, as a curve along the keyboard: 1 from A0 for its
/// `singleStrings`, then 2 for its `doubleStrings`, then 3, each step between neighbouring keys.
[[nodiscard]] constexpr engine_core::Curve stringsCurve(const StringScale& scale) {
    const std::array<std::size_t, 3> bands{scale.singleStrings, scale.doubleStrings,
                                           engine_core::keyCount};
    std::array<engine_core::CurvePoint, 2 * bands.size()> points{};
    std::size_t count = 0;
    std::size_t key = 0;
    for (std::size_t band = 0; band < bands.size() && key < engine_core::keyCount; ++band) {
        const std::size_t end = std::min(key + bands.at(band), engine_core::keyCount);
        if (end == key) {
            continue;
        }
        const auto strings = static_cast<double>(band + 1);
        points.at(count++) = {engine_core::lowestNote + static_cast<int>(key), strings};
        // A band reaching C8 needs no end point: the curve stays level past its last.
        if (end - 1 > key && end < engine_core::keyCount) {
            points.at(count++) = {engine_core::lowestNote + static_cast<int>(end - 1), strings};
        }
        key = end;
    }
    return engine_core::Curve(std::span(points).first(count));
}

} // namespace pianolab::models
