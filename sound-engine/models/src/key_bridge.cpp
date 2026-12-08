#include <pianolab/models/key_bridge.hpp>

#include <cmath>
#include <complex>
#include <numbers>
#include <optional>

namespace pianolab::models {

namespace {

using Complex = std::complex<double>;

/// The modes per hertz of `guide`'s waves with `m` half-waves across it, at `frequency` hertz
/// (Boutillon and Ege 2013, eqs. 16, 18 and 19, one term of the sum). None until the strip's
/// length holds half a wave along it: below that it has no mode, and the formula's cut-on
/// singularity, where the wave along it is infinitely long, is never reached.
double guideDensity(const KeyBridge& bridge, const Waveguide& guide, int m,
                    double frequency) noexcept {
    using std::numbers::pi;
    const double across = pi / guide.width; // k_p
    const double cutOn =
        static_cast<double>(m * m) * across * across * bridge.rigidity / (2.0 * pi); // m^2 f_g
    const double f = frequency / cutOn;
    if (f <= 1.0) {
        return 0.0;
    }
    const double gamma = bridge.gamma;
    const double s = std::sqrt((f * f) - (1.0 - (gamma * gamma)));
    const double along2 = bridge.zeta * (s - gamma); // (k_y / (m k_p))^2
    const double along = static_cast<double>(m) * across * std::sqrt(along2);
    if (along * guide.length < pi) {
        return 0.0;
    }
    return guide.length * guide.width / (pi * bridge.rigidity) * f / (static_cast<double>(m) * s) *
           std::sqrt(bridge.zeta / (s - gamma));
}

/// The mobility of one strip at its middle: each wave across it with an odd number of half-waves
/// (the even ones have a node there) adds its modes per hertz over twice the strip's mass, as a
/// beam's, (1 - i) times that (eqs. 27 and 28).
Complex guideMobility(const KeyBridge& bridge, const Waveguide& guide, double frequency) noexcept {
    double density = 0.0;
    for (int m = 1;; m += 2) {
        const double cutOn = static_cast<double>(m * m) * bridge.rigidity * std::numbers::pi /
                             (2.0 * guide.width * guide.width);
        if (cutOn >= frequency) {
            break;
        }
        density += guideDensity(bridge, guide, m, frequency);
    }
    const double g = density / (2.0 * guide.mass);
    return {g, -g};
}

} // namespace

std::complex<double> mobility(const KeyBridge& bridge, double frequency) noexcept {
    using std::numbers::pi;
    if (frequency < bridge.upTo) {
        const double omega = 2.0 * pi * frequency;
        Complex sum{};
        for (const BridgeMode& mode : bridge.modes) {
            const double w = 2.0 * pi * mode.frequency;
            sum += mode.weight / Complex{(w * w) - (omega * omega), bridge.lossFactor * w * omega};
        }
        return Complex{0.0, omega} * sum;
    }
    // The board under the bridge.
    Complex board{};
    if (frequency >= bridge.cutoff) {
        for (const Waveguide& guide : bridge.guides) {
            const Complex y = guideMobility(bridge, guide, frequency);
            if (y != Complex{}) {
                board += 1.0 / y;
            }
        }
    }
    if (board == Complex{}) {
        board = 1.0 / bridge.plate;
    }
    // The bridge on it: an infinite beam's impedance at its middle, 2 (1 + i) m' c, c its bending
    // waves' speed (EI / m')^(1/4) sqrt(omega), its mobility (1 - i) / (4 m' c).
    Complex beam{};
    if (bridge.bridgeMass > 0.0) {
        const double speed = std::pow(bridge.bridgeStiffness / bridge.bridgeMass, 0.25) *
                             std::sqrt(2.0 * pi * frequency);
        beam = 2.0 * Complex{1.0, 1.0} * bridge.bridgeMass * speed;
    }
    return 1.0 / (board + beam);
}

std::optional<BoardResonance> resonance(const KeyBridge& bridge, double frequency) noexcept {
    using std::numbers::pi;
    if (frequency >= bridge.upTo) {
        return std::nullopt;
    }
    const Complex s{0.0, 2.0 * pi * frequency};
    std::optional<BoardResonance> strongest;
    double most = 0.0;
    for (const BridgeMode& mode : bridge.modes) {
        const double w = 2.0 * pi * mode.frequency;
        const double eta = bridge.lossFactor;
        const Complex pole{-eta * w / 2.0, w * std::sqrt(1.0 - (eta * eta / 4.0))};
        const Complex residue = mode.weight * pole / (pole - std::conj(pole));
        const double size = std::abs(residue / (s - pole));
        if (size > most) {
            most = size;
            strongest = BoardResonance{.pole = pole, .residue = residue};
        }
    }
    return strongest;
}

std::complex<double> feltMobility(const KeyBridge& bridge, double frequency) noexcept {
    using std::numbers::pi;
    if (frequency >= sympathyTop || bridge.diffuse.empty()) {
        return mobility(bridge, frequency);
    }
    const double omega = 2.0 * pi * frequency;
    std::complex<double> sum{};
    for (const auto* modes : {&bridge.modes, &bridge.diffuse}) {
        for (const BridgeMode& mode : *modes) {
            const double w = 2.0 * pi * mode.frequency;
            sum += mode.weight /
                   std::complex<double>{(w * w) - (omega * omega), bridge.lossFactor * w * omega};
        }
    }
    return std::complex<double>{0.0, omega} * sum;
}

} // namespace pianolab::models
