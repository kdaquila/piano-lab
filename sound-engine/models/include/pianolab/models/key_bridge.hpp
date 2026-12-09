#pragma once

#include <complex>
#include <cstddef>
#include <optional>
#include <vector>

/// The board as one key's strings feel it at their bridge point (step 6.4): its mobility, the
/// bridge's velocity for each newton the strings push on it, at each frequency. Below the
/// frequency its modes are solved up to, that's the sum of its modes (Boutillon and Ege, J. Sound
/// Vib. 2013, arXiv:1305.3057, eq. 21), the bridges included. Above it, the bridge point is the
/// bridge, a beam glued along the board, on the board: their impedances add, as they move
/// together there. The bridge is an infinite beam (Cremer, Heckl and Petersson, "Structure-borne
/// sound"; a beam's modes per hertz over four times its mass, as Boutillon and Ege's eqs. 12
/// and 27). The board, above its rib cutoff, is the strips between the ribs, which carry waves
/// along them as waveguides, described by how many modes those have per hertz (eqs. 18, 19, 27,
/// 28); between the two (only when the cutoff is above what's solved), the plain plate's mean.
namespace pianolab::models {

/// The highest frequency, in hertz, at which the strings ring along with each other (step 6.6):
/// a little above C8's fundamental, so every string's first partials answer. Above it the board's
/// mobility has fallen and the strings' own losses have risen, so what one string's partials hand
/// another is lost under its own sound.
inline constexpr double sympathyTop = 5'000.0;

/// The most of the board's stand-in modes above its solved ones (`KeyBridge::diffuse`).
inline constexpr std::size_t maxDiffuseModes = 512;

/// One of the board's modes, as a key's bridge point feels it.
struct BridgeMode {
    double frequency = 0.0; ///< Hz
    /// The square of the mode's mass-normalised shape at the bridge point, in 1/kg: how much of
    /// the push there goes into the mode, and how much of the mode shows there.
    double weight = 0.0;
    /// The mode's mass-normalised shape there itself, in 1/sqrt(kg), its sign included: how the
    /// push there drives it, and so how it's heard (`BoardSound`).
    double shape = 0.0;
    /// How much of its energy it loses each cycle, over 2 pi (`modeLoss`).
    double lossFactor = 0.0;
};

/// A strip of the board between two ribs, as a waveguide (Boutillon and Ege 2013, section 3).
struct Waveguide {
    double width = 0.0;  ///< metres: from rib to rib (its waves across it are half-waves of it)
    double length = 0.0; ///< metres: along the ribs, from rim to rim
    double mass = 0.0;   ///< kg: its spruce
};

/// One key's bridge point on the board.
struct KeyBridge {
    /// The modes solved, lowest first, and the frequency they're solved up to (Hz): below it,
    /// the board is their sum. None, up to 0 Hz, where the bridge point is off the solved board
    /// (or there's none): there it's the plain plate at every frequency.
    std::vector<BridgeMode> modes;
    double upTo = 0.0;
    /// How much of the board's energy is lost each cycle, over 2 pi, in the board itself (each
    /// solved mode has its own, `BridgeMode::lossFactor`, the rim's share counted).
    double lossFactor = 0.0;
    /// Hz: the rib cutoff. Above it, the board is the strips around the bridge point.
    double cutoff = 0.0;
    /// s/kg: the plain plate's mean mobility, between `upTo` and `cutoff`: its modes per hertz over
    /// four times its mass (Skudrzyk's mean; Ege and Boutillon, ISMA 2010, arXiv:1210.5688, eq. 5),
    /// with the orthotropic plate's modes per hertz (Boutillon and Ege 2013, eq. 9), a real
    /// number.
    double plate = 0.0;
    /// The strip the bridge point is on and its neighbours on each side, which the bridge joins
    /// (eq. 20): their impedances add.
    std::vector<Waveguide> guides;
    /// The bridge there, as a beam: its weight per metre (kg/m) and its bending stiffness (N m^2);
    /// none where the bridge point is off the board.
    double bridgeMass = 0.0;
    double bridgeStiffness = 0.0;
    /// The spruce there: sqrt(D1 / rho h), in m^2/s, D1 its bending stiffness along the grain
    /// (across the ribs); zeta = sqrt(D1 / D2), and gamma = D3 / sqrt(D1 D2) (eqs. 5 to 7).
    double rigidity = 0.0;
    /// kg/m^2: the spruce's mass per area there.
    double surfaceMass = 0.0;
    double zeta = 1.0;
    double gamma = 0.0;
    /// Above the modes solved, up to `sympathyTop`, the board as it carries one key's strings'
    /// motion to another's (step 6.6): stand-in modes, the same at every key, as many per hertz as
    /// the board has there, each with the shape of a bending wave crossing the board in its own
    /// direction, so two bridge points near each other move alike and far ones independently, as
    /// in a diffuse field. Each is as strong at this point as the board's mobility here says: their
    /// mean mobility is its real part (see `keyBridges`). Only sympathy uses them: what's heard
    /// and the strings' own losses take the board as `mobility` says.
    std::vector<BridgeMode> diffuse;
};

/// The board's mobility at `bridge` at `frequency` hertz, in s/kg, as a complex number in the
/// exp(i omega t) convention: its real part takes energy from the strings, its imaginary part is
/// the bridge's springiness (positive) or its mass (negative).
[[nodiscard]] std::complex<double> mobility(const KeyBridge& bridge, double frequency) noexcept;

/// The board's mobility at `bridge` at `frequency` hertz as the strings feel it, in s/kg (step
/// 6.6). Where the board carries one key's strings' motion to another's (below `sympathyTop`),
/// it's the sum over the same modes that carry it, the solved ones and the stand-ins above them
/// (`diffuse`): so a string pulls on itself through the board as it pulls on the others, and the
/// strings and board together only ever lose energy. (The board's smooth mobility above the solved
/// modes is these stand-ins' average.) Above it, or with no stand-ins, `mobility`.
[[nodiscard]] std::complex<double> feltMobility(const KeyBridge& bridge, double frequency) noexcept;

/// One of the board's modes as a term of its mobility, residue / (s - pole), s the Laplace
/// variable (i omega on the frequency axis): its pole, -eta omega_n / 2 + i omega_n
/// sqrt(1 - eta^2 / 4), and its residue there, phi^2 pole / (pole - conj(pole)), in s/kg per
/// second. Its conjugate pole's term is the rest of it.
struct BoardResonance {
    std::complex<double> pole;
    std::complex<double> residue;
};

/// The board's mode at `bridge` that the mobility at `frequency` hertz owes most to, as a term
/// of it; none above the frequency the modes are solved up to, or with none solved. Near one of
/// the board's modes, a string's partial and the mode can't be taken apart: see `unison`.
[[nodiscard]] std::optional<BoardResonance> resonance(const KeyBridge& bridge,
                                                      double frequency) noexcept;

} // namespace pianolab::models
