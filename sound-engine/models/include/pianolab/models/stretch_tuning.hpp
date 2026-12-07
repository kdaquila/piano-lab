#pragma once

#include <pianolab/engine_core/keyboard.hpp>
#include <pianolab/engine_core/tuning.hpp>
#include <pianolab/models/bridge_mobility.hpp>
#include <pianolab/models/string_key.hpp>

#include <array>

/// Stretch tuning: each key tuned the way an aural tuner tunes a real piano, by lining up the
/// partials of its octaves, instead of every key's pitch at strict equal temperament.
///
/// A stiff string's partials sit sharp of whole multiples of its pitch (see `string_key.hpp`), so
/// an octave whose partials line up is a little wider than 2:1. Tuned that way across the
/// keyboard, the pitches drift flat toward the bass and sharp toward the treble: the Railsback
/// curve, within a few cents of equal temperament in the middle and tens of cents at the ends.
///
/// The model is Rigaud, David and Daudet's ("A parametric model and estimation techniques for the
/// inharmonicity and tuning of the piano", JASA 133(5), 2013). An octave is tuned so the lower
/// note's partial 2 rho meets the upper note's partial rho:
///
///     F0(m + 12) = 2 F0(m) sqrt((1 + B(m) 4 rho^2) / (1 + B(m + 12) rho^2)),
///
/// with F0 the ideal string fundamental, B each string's inharmonicity, and rho the octave type
/// along the keyboard: rho(m) = (kappa / 2) (1 - erf((m - m0) / alpha)) + 1, wide in the bass
/// (where the ear hears a note's pitch in its 3rd to 5th partials) and easing to 2:1 at the top.
/// kappa comes from `TuningConfig::bassOctave`; m0 = 60 and alpha = 25 are the paper's.
///
/// The paper tunes the A's by octaves from A4 and fits a polynomial through them for the other
/// keys. This tunes as a tuner does instead: it sets the temperament octave A3-A4 first, A3 an
/// octave from A4 and the keys between dividing it evenly, then tunes every other key by octaves
/// out from those. So every key is tuned by the model's own octaves, C8 included.
///
/// A string's B follows its tension, so the pitch it's tuned to (see `string_key.hpp`): the
/// tuning is repeated, each time for the strings at the pitches the last one gave, until the
/// pitches settle. So doubling the stretch doesn't quite double every key's cents.
///
/// No octave is widened or narrowed by more than `maxOctaveStretch`: real pianos' stay within
/// about 20 cents, and strings far stiffer than any piano's (which the settings allow) would
/// otherwise tune the bass octaves apart by whole octaves.
namespace pianolab::models {

/// The most an octave is tuned wider (or narrower) than 2:1, in cents: a semitone, beyond which
/// it no longer sounds like an octave at all.
inline constexpr double maxOctaveStretch = 100.0;

/// Where the octave type is halfway between its bass value and 2:1 (middle C), and how quickly
/// it changes along the keyboard, in semitones: Rigaud et al.'s m0 and alpha.
inline constexpr double octaveTypeMiddle = 60.0;
inline constexpr double octaveTypeSpread = 25.0;

/// The octave type rho for the octave whose lower note is MIDI `note`: which partials it lines up
/// (the lower note's 2 rho with the upper note's rho).
[[nodiscard]] double octaveType(const engine_core::TuningConfig& tuning, int note) noexcept;

/// Every key's pitch (its first partial) in hertz, A0 first: stretch-tuned from A4 at
/// `tuning.a4Hz` for strings set by `string`, and `tuning.stretch` of the way from equal
/// temperament to that, on a bridge that doesn't give: the model's own octaves.
[[nodiscard]] std::array<double, engine_core::keyCount>
stretchTuning(const engine_core::TuningConfig& tuning, const StringConfig& string);

/// The same, the strings on `bridges` (step 6.4): the board moves each partial a little, by its
/// give at the partial's frequency (see `unison`), so the tuner lines up the partials as they
/// sound on it, each octave widened by the cents the board moves its lower note's partial 2 rho
/// and its upper note's pitch up, less those it moves the upper note's partial rho and the lower
/// note's pitch (a partial between two whole numbers moved as between theirs). As a tuner, who
/// checks each octave against the intervals within it, hears a partial one of the board's modes
/// pulls as a wolf and doesn't tune the octave to it, the widening the board adds is averaged
/// over an octave of neighbouring octaves (six keys each side, the outer two half-weighted), so
/// one resonance doesn't carry the octaves below it. Each pitch here
/// is the struck unison's, `Unison::sharedFrequency`; the strings are tuned to sound there
/// (`tunedOnBoard`).
[[nodiscard]] std::array<double, engine_core::keyCount>
stretchTuning(const engine_core::TuningConfig& tuning, const StringConfig& string,
              const KeyBridges& bridges);

} // namespace pianolab::models
