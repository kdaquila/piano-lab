#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/tuning.hpp>
#include <pianolab/models/stretch_tuning.hpp>
#include <pianolab/models/string_key.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace pianolab::models {

double octaveType(const engine_core::TuningConfig& tuning, int note) noexcept {
    const double kappa = tuning.bassOctave - 1.0;
    const double along = (static_cast<double>(note) - octaveTypeMiddle) / octaveTypeSpread;
    return ((kappa / 2.0) * (1.0 - std::erf(along))) + 1.0;
}

namespace {

constexpr int a4 = 69;
constexpr int a3 = a4 - 12;

std::size_t index(int note) noexcept {
    return static_cast<std::size_t>(note - engine_core::lowestNote);
}

/// Every key's pitch tuned by `tuning` for strings of inharmonicity `b` (see `stretchTuning`).
std::array<double, engine_core::keyCount>
tuneFor(const engine_core::TuningConfig& tuning,
        const std::array<double, engine_core::keyCount>& b) noexcept {
    // How many cents each key's pitch is from equal temperament, once tuned. The model works in
    // cents, so it doesn't depend on the tuning pitch.
    std::array<double, engine_core::keyCount> cents{};
    // How many cents wider than 2:1 the octave from MIDI `lower` is, between the pitches (first
    // partials) of its two notes: the ideal fundamentals' ratio from the model, times each pitch's
    // sqrt(1 + B) over its fundamental.
    const auto widening = [&](int lower) {
        const double rho = octaveType(tuning, lower);
        const double low = b.at(index(lower));
        const double high = b.at(index(lower + 12));
        const double fundamentals =
            std::sqrt((1.0 + (low * 4.0 * rho * rho)) / (1.0 + (high * rho * rho)));
        const double pitches = std::sqrt((1.0 + high) / (1.0 + low));
        return std::clamp(1200.0 * std::log2(fundamentals * pitches), -maxOctaveStretch,
                          maxOctaveStretch);
    };

    // The temperament octave: A4 at the tuning pitch, A3 an octave below it, and the keys between
    // dividing that octave evenly.
    cents.at(index(a3)) = -widening(a3);
    for (int note = a3 + 1; note < a4; ++note) {
        cents.at(index(note)) = cents.at(index(a3)) * static_cast<double>(a4 - note) / 12.0;
    }
    // Then every key above by octaves up, and every key below by octaves down.
    for (int note = a4 + 1; note <= engine_core::highestNote; ++note) {
        cents.at(index(note)) = cents.at(index(note - 12)) + widening(note - 12);
    }
    for (int note = a3 - 1; note >= engine_core::lowestNote; --note) {
        cents.at(index(note)) = cents.at(index(note + 12)) - widening(note);
    }

    std::array<double, engine_core::keyCount> pitches{};
    for (int note = engine_core::lowestNote; note <= engine_core::highestNote; ++note) {
        pitches.at(index(note)) = engine_core::equalTemperament(note, tuning.a4Hz) *
                                  std::exp2(tuning.stretch * cents.at(index(note)) / 1200.0);
    }
    return pitches;
}

} // namespace

std::array<double, engine_core::keyCount> stretchTuning(const engine_core::TuningConfig& tuning,
                                                        const StringConfig& string) noexcept {
    // A string's B depends on its tension, so on the pitch it's tuned to, which depends on B.
    // Tuned first for the strings at equal temperament, then again for them at the pitches that
    // gives, until the pitches settle. Stretching moves a pitch by tens of cents, which moves B by
    // a few percent, so each tuning moves the pitches far less than the one before: a handful
    // settle them to a billionth of a cent.
    std::array<double, engine_core::keyCount> pitches{};
    for (int note = engine_core::lowestNote; note <= engine_core::highestNote; ++note) {
        pitches.at(index(note)) = engine_core::equalTemperament(note, tuning.a4Hz);
    }
    constexpr int mostTunings = 64;
    constexpr double settledCents = 1e-9;
    for (int tuned = 0; tuned < mostTunings; ++tuned) {
        std::array<double, engine_core::keyCount> b{};
        for (int note = engine_core::lowestNote; note <= engine_core::highestNote; ++note) {
            b.at(index(note)) = inharmonicity(string, note, pitches.at(index(note)));
        }
        const auto next = tuneFor(tuning, b);
        double moved = 0.0;
        for (std::size_t i = 0; i < engine_core::keyCount; ++i) {
            moved = std::max(moved, std::abs(1200.0 * std::log2(next.at(i) / pitches.at(i))));
        }
        pitches = next;
        if (moved < settledCents) {
            break;
        }
    }
    return pitches;
}

} // namespace pianolab::models
