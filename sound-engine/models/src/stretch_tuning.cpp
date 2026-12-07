#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/tuning.hpp>
#include <pianolab/models/bridge_mobility.hpp>
#include <pianolab/models/stretch_tuning.hpp>
#include <pianolab/models/string_key.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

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

/// How many cents each key's partials sound from the stiff string's, on its bridge point: by
/// key, A0 first, then by partial number less one. None on a bridge that doesn't give.
using Shifts = std::array<std::vector<double>, engine_core::keyCount>;

/// The shift of the partial numbered `number` (a whole number or between two), between the two
/// whole-numbered ones around it.
double shiftAt(const std::vector<double>& shifts, double number) noexcept {
    if (shifts.empty()) {
        return 0.0;
    }
    const double at = std::clamp(number - 1.0, 0.0, static_cast<double>(shifts.size() - 1));
    const auto below = static_cast<std::size_t>(std::floor(at));
    const std::size_t above = std::min(below + 1, shifts.size() - 1);
    const double t = at - static_cast<double>(below);
    return ((1.0 - t) * shifts.at(below)) + (t * shifts.at(above));
}

/// Every key's pitch tuned by `tuning` for strings of inharmonicity `b`, their partials moved by
/// `shifts` (see `stretchTuning`).
std::array<double, engine_core::keyCount>
tuneFor(const engine_core::TuningConfig& tuning, const std::array<double, engine_core::keyCount>& b,
        const Shifts& shifts) noexcept {
    // How many cents each key's pitch is from equal temperament, once tuned. The model works in
    // cents, so it doesn't depend on the tuning pitch.
    std::array<double, engine_core::keyCount> cents{};
    // How much wider the board makes the octave from each key, as its partials sound there: the
    // lower note's 2 rho and the upper note's pitch up, the upper note's rho and the lower's pitch
    // down. On one of the board's modes a partial is pulled a few cents, and three strings pull
    // three times as hard; lined up exactly, that one partial would carry the whole octave below
    // it, and every octave below that. A tuner checks each octave against the intervals within it
    // (its fifths and fourths, its thirds and sixths, the chromatic run), so a single resonance is
    // heard as a wolf and left; what moves the octave is the board's pull on the keys around it.
    // So the board's widening is averaged over an octave of neighbouring octaves, centred on it.
    constexpr int topOctave = engine_core::highestNote - 12;
    std::array<double, engine_core::keyCount> pulled{};
    for (int lower = engine_core::lowestNote; lower <= topOctave; ++lower) {
        const double rho = octaveType(tuning, lower);
        const auto& lowShifts = shifts.at(index(lower));
        const auto& highShifts = shifts.at(index(lower + 12));
        pulled.at(index(lower)) = shiftAt(lowShifts, 2.0 * rho) - shiftAt(highShifts, rho) +
                                  shiftAt(highShifts, 1.0) - shiftAt(lowShifts, 1.0);
    }
    const auto board = [&](int lower) {
        // An octave's span of them, six keys each side, the outer two half-weighted; nearer the
        // ends of the keyboard, those there are.
        double sum = 0.0;
        double weight = 0.0;
        for (int key = lower - 6; key <= lower + 6; ++key) {
            if (key < engine_core::lowestNote || key > topOctave) {
                continue;
            }
            const double w = std::abs(key - lower) == 6 ? 0.5 : 1.0;
            sum += w * pulled.at(index(key));
            weight += w;
        }
        return sum / weight;
    };
    // How many cents wider than 2:1 the octave from MIDI `lower` is, between the pitches (first
    // partials) of its two notes: the ideal fundamentals' ratio from the model, times each pitch's
    // sqrt(1 + B) over its fundamental, and the board's widening.
    const auto widening = [&](int lower) {
        const double rho = octaveType(tuning, lower);
        const double low = b.at(index(lower));
        const double high = b.at(index(lower + 12));
        const double fundamentals =
            std::sqrt((1.0 + (low * 4.0 * rho * rho)) / (1.0 + (high * rho * rho)));
        const double pitches = std::sqrt((1.0 + high) / (1.0 + low));
        return std::clamp((1200.0 * std::log2(fundamentals * pitches)) + board(lower),
                          -maxOctaveStretch, maxOctaveStretch);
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

std::array<double, engine_core::keyCount> tune(const engine_core::TuningConfig& tuning,
                                               const StringConfig& string,
                                               const KeyBridges* bridges) {
    // A string's B depends on its tension, so on the pitch it's tuned to, which depends on B.
    // Tuned first for the strings at equal temperament, then again for them at the pitches that
    // gives, until the pitches settle. Stretching moves a pitch by tens of cents, which moves B by
    // a few percent, so each tuning moves the pitches far less than the one before: a handful
    // settle them to a billionth of a cent. The board's shifts are taken again only for the first
    // few: near one of its modes, a partial's shift can move as fast as the pitch, which would
    // keep the tuning from settling, and a few tunings in, the pitches have long stopped moving
    // by enough to change them.
    std::array<double, engine_core::keyCount> pitches{};
    for (int note = engine_core::lowestNote; note <= engine_core::highestNote; ++note) {
        pitches.at(index(note)) = engine_core::equalTemperament(note, tuning.a4Hz);
    }
    // The partials an octave lines up, at most: the lower note's 2 rho, rho at most bassOctave.
    const auto partials = static_cast<std::size_t>(std::ceil(2.0 * tuning.bassOctave)) + 1;
    constexpr int shiftTunings = 3;
    constexpr int mostTunings = 64;
    constexpr double settledCents = 1e-9;
    Shifts shifts;
    for (int tuned = 0; tuned < mostTunings; ++tuned) {
        std::array<double, engine_core::keyCount> b{};
        for (int note = engine_core::lowestNote; note <= engine_core::highestNote; ++note) {
            const double pitch = pitches.at(index(note));
            b.at(index(note)) = inharmonicity(string, note, pitch);
            if (bridges != nullptr && tuned < shiftTunings) {
                // The strings tuned so the key sounds at its pitch, and how far each partial
                // they sound is from where the model, which has the key sound there, puts it.
                const KeyBridge& bridge = bridges->at(index(note));
                const double strung = tunedOnBoard(string, note, pitch, bridge);
                auto& key = shifts.at(index(note));
                key.assign(partials, 0.0);
                for (std::size_t n = 0; n < partials; ++n) {
                    const int number = static_cast<int>(n) + 1;
                    const double model = pitch * partialRatio(number, b.at(index(note)));
                    const double sounds =
                        unison(string, note, strung, number, bridge).sharedFrequency;
                    key.at(n) = 1200.0 * std::log2(sounds / model);
                }
            }
        }
        const auto next = tuneFor(tuning, b, shifts);
        double moved = 0.0;
        for (std::size_t i = 0; i < engine_core::keyCount; ++i) {
            moved = std::max(moved, std::abs(1200.0 * std::log2(next.at(i) / pitches.at(i))));
        }
        pitches = next;
        if (moved < settledCents && tuned >= shiftTunings) {
            break;
        }
    }
    return pitches;
}

} // namespace

std::array<double, engine_core::keyCount> stretchTuning(const engine_core::TuningConfig& tuning,
                                                        const StringConfig& string) {
    return tune(tuning, string, nullptr);
}

std::array<double, engine_core::keyCount> stretchTuning(const engine_core::TuningConfig& tuning,
                                                        const StringConfig& string,
                                                        const KeyBridges& bridges) {
    return tune(tuning, string, &bridges);
}

} // namespace pianolab::models
