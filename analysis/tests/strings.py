"""The strings' physics, written again here to check the engine against: each key's tension and
inharmonicity from its design (step 4.3), and the stretch tuning that follows from them.

The string scales come from the settings schema `piano-lab-audio schema` prints, as the web
server's tests keep a copy of it (a C++ test checks the copy is the program's own), so these
tests use the same published numbers the piano does, read independently of its code.
"""

import json
import math
from collections.abc import Mapping
from functools import cache
from pathlib import Path

import numpy as np
from scipy.interpolate import PchipInterpolator

_SCHEMA = Path(__file__).parents[2] / "web-server" / "tests" / "fixtures" / "settings-schema.json"

#: The materials, as the engine has them: steel's density and Young's modulus is a setting.
STEEL_DENSITY = 7850.0
COPPER_DENSITY = 8920.0
#: What the strings lose inside themselves and to the air (step 5.1), as the engine has it: the
#: air's viscosity (kg/(m s)) and density (kg/m^3), the steel's viscoelastic loss angle, and
#: Zener's thermoelasticity of the bent wire (step 7.3): high-carbon steel's expansion (1/K),
#: heat capacity (J/(kg K)) and thermal diffusivity (m^2/s), at room temperature (K). What they
#: lose to the board (step 6.4) follows its modes, which only the engine solves; the tests bound
#: it instead, with `MOST_GIVE`.
AIR_VISCOSITY = 1.8e-5
AIR_DENSITY = 1.2
LOSS_ANGLE = 4.5e-3
STEEL_EXPANSION = 1.2e-5
STEEL_HEAT_CAPACITY = 460.0
STEEL_DIFFUSIVITY = 1.25e-5
ROOM_TEMPERATURE = 293.0
#: The most a real board gives at its bridges on average, in s/kg: three times what Wogram
#: measured on a grand's between 100 Hz and 1 kHz, about 1/1000 s/kg ("Akustische Untersuchungen
#: an Klavieren", 1981), as the engine's own tests bound its board's average there
#: (bridge_mobility_tests.cpp). A ceiling on what the board takes away from its modes only: on one,
#: its give peaks far higher, and the tests allow for that separately (`decays_on_board`).
MOST_GIVE = 3e-3
#: The largest B a string's design gives, before the `inharmonicity` scale.
MAX_STRING_B = 1.0
#: The most an octave is tuned wider or narrower than 2:1, in cents.
MAX_OCTAVE_STRETCH = 100.0

A4 = 69
KEYS = range(21, 109)

Curve = list[list[float]]


@cache
def presets() -> dict[str, dict[str, object]]:
    """The presets, by name: each one's settings, by full name."""
    schema = json.loads(_SCHEMA.read_text(encoding="utf-8"))
    return {preset["name"]: preset["values"] for preset in schema["presets"]}


def curve_at(curve: Curve, midi: int) -> float:
    """A curve's value at key `midi`: a monotone cubic through its points' logarithms (SciPy's
    `PchipInterpolator`, as the engine's), level beyond its ends."""
    keys = [point[0] for point in curve]
    if len(keys) == 1 or midi <= keys[0]:
        return float(curve[0][1])
    if midi >= keys[-1]:
        return float(curve[-1][1])
    logs = np.log([point[1] for point in curve])
    return float(np.exp(PchipInterpolator(keys, logs)(midi)))


class Strings:
    """A piano's strings, from the string-design settings (a preset's values)."""

    def __init__(self, values: Mapping[str, object], inharmonicity: float = 1.0) -> None:
        self.values = values
        self.scale = inharmonicity

    def _curve(self, name: str, midi: int) -> float:
        curve = self.values[f"string.{name}"]
        assert isinstance(curve, list)
        return curve_at(curve, midi)

    def mu(self, midi: int) -> float:
        """Weight per metre, kg/m: the steel core, and the copper winding on wound keys."""
        core = self._curve("coreDiameter", midi) / 1000
        mu = STEEL_DENSITY * math.pi * core * core / 4
        wound = self.values["string.woundStrings"]
        assert isinstance(wound, (int, float))
        if midi - 21 < wound:
            w = self._curve("windingDiameter", midi) / 1000
            mu += COPPER_DENSITY * math.pi**2 * w * (core + w) / 4
        return mu

    def _tuned(self, midi: int, pitch: float) -> tuple[float, float]:
        """The string's own B and its tension (N), tuned so its first partial is at `pitch`."""
        length = self._curve("length", midi) / 1000
        core = self._curve("coreDiameter", midi) / 1000
        modulus = self._curve("youngsModulus", midi) * 1e9
        bending = math.pi**3 * modulus * core**4 / (64 * length * length)
        flexible = 4 * self.mu(midi) * length * length * pitch * pitch
        c = min(bending / flexible, MAX_STRING_B / (1 + MAX_STRING_B))
        b = c / (1 - c)
        return b, flexible / (1 + b)

    def tension(self, midi: int, pitch: float) -> float:
        return self._tuned(midi, pitch)[1]

    def b(self, midi: int, pitch: float) -> float:
        """The inharmonicity coefficient, times the `inharmonicity` scale."""
        return self.scale * self._tuned(midi, pitch)[0]

    def longitudinal_hz(self, midi: int, number: int) -> float:
        """Where longitudinal mode `number` of `midi`'s string rings, before it's kept clear of
        the partials' sums (step 5.3): k / (2 L) sqrt(E S / mu), the steel core stretching and
        the whole string's weight moving (Bank and Sujbert, JASA 117(4), 2005)."""
        length = self._curve("length", midi) / 1000
        core = self._curve("coreDiameter", midi) / 1000
        modulus = self._curve("youngsModulus", midi) * 1e9
        stiffness = modulus * math.pi * core * core / 4
        return number / (2 * length) * math.sqrt(stiffness / self.mu(midi))

    def decay_rate(self, midi: int, pitch: float, number: int, give: float) -> float:
        """How fast partial `number` of `midi`'s string, tuned to `pitch`, decays while held, in
        nepers per second (its T60 is ln(1000) over it), on a bridge that gives `give` s/kg (the
        real part of its mobility, 0 for a rigid one): what it loses to the bridge, T / L give,
        plus pi f / Q at its frequency f, with Valette and Cuesta's air drag and viscoelasticity
        (Issanchou et al., JSV 393, 2017, eq. 12, and their loss angle for steel), and Zener's
        thermoelasticity of the bent wire, 1/Q = strength w t / (1 + (w t)^2) of bending's share,
        t = d^2 / (13.55 D)."""
        length = self._curve("length", midi) / 1000
        core = self._curve("coreDiameter", midi) / 1000
        modulus = self._curve("youngsModulus", midi) * 1e9
        wound = self.values["string.woundStrings"]
        assert isinstance(wound, (int, float))
        outside = core
        if midi - 21 < wound:
            outside += 2 * self._curve("windingDiameter", midi) / 1000
        mu = self.mu(midi)
        tension = self.tension(midi, pitch)
        bending = modulus * math.pi * core**4 / 64
        b = self.b(midi, pitch)
        f = pitch * number * math.sqrt((1 + b * number * number) / (1 + b))
        bridge = tension / length * give
        drag = 2 * math.pi * AIR_VISCOSITY + 2 * math.pi * outside * math.sqrt(
            math.pi * AIR_VISCOSITY * AIR_DENSITY * f
        )
        air = drag / (2 * math.pi * mu * f)
        # Bending's share of the mode's stiffness, E I k^2 / (T + E I k^2), k = n pi / L.
        bent = bending * (number * math.pi / length) ** 2 / tension
        share = bent / (1 + bent)
        viscoelastic = LOSS_ANGLE * share
        strength = (
            modulus * STEEL_EXPANSION**2 * ROOM_TEMPERATURE / (STEEL_DENSITY * STEEL_HEAT_CAPACITY)
        )
        wt = 2 * math.pi * f * core * core / (13.55 * STEEL_DIFFUSIVITY)
        thermoelastic = strength * share * wt / (1 + wt * wt)
        return bridge + math.pi * f * (air + viscoelastic + thermoelastic)


def octave_type(midi: int, bass_octave: float = 4.5) -> float:
    """Which partials the octave from `midi` up lines up (the lower note's 2 rho with the upper's
    rho): Rigaud et al.'s rho, with piano-lab's built-in octave type in the bass."""
    return (bass_octave - 1.0) / 2.0 * (1.0 - math.erf((midi - 60.0) / 25.0)) + 1.0


def equal_temperament(midi: int, a4_hz: float = 440.0) -> float:
    return float(a4_hz * 2.0 ** ((midi - A4) / 12.0))


def _cents_for(b: Mapping[int, float]) -> dict[int, float]:
    """Every key's cents from equal temperament, stretch-tuned for strings of inharmonicity `b`:
    the temperament octave A3-A4 first, A3 an octave from A4 and the keys between dividing it
    evenly, then every other key by octaves out from those."""

    def widening(lower: int) -> float:
        rho = octave_type(lower)
        low, high = b[lower], b[lower + 12]
        fundamentals = math.sqrt((1 + low * 4 * rho * rho) / (1 + high * rho * rho))
        cents = 1200.0 * math.log2(fundamentals * math.sqrt((1 + high) / (1 + low)))
        return max(-MAX_OCTAVE_STRETCH, min(cents, MAX_OCTAVE_STRETCH))

    cents = {A4: 0.0, A4 - 12: -widening(A4 - 12)}
    for midi in range(A4 - 11, A4):
        cents[midi] = cents[A4 - 12] * (A4 - midi) / 12
    for midi in range(A4 + 1, 109):
        cents[midi] = cents[midi - 12] + widening(midi - 12)
    for midi in range(A4 - 13, 20, -1):
        cents[midi] = cents[midi + 12] - widening(midi)
    return cents


def stretch_cents(strings: Strings) -> dict[int, float]:
    """Every key's cents from equal temperament, stretch-tuned for `strings`. A string's B
    follows the pitch it's tuned to, so the tuning is repeated until the pitches settle."""
    cents = dict.fromkeys(KEYS, 0.0)
    for _ in range(64):
        b = {m: strings.b(m, equal_temperament(m) * 2 ** (cents[m] / 1200)) for m in KEYS}
        settled = _cents_for(b)
        moved = max(abs(settled[m] - cents[m]) for m in KEYS)
        cents = settled
        if moved < 1e-9:
            break
    return cents


def toml_values(values: Mapping[str, object]) -> str:
    """Settings as settings.toml lines, grouped under their sections."""
    sections: dict[str, list[str]] = {}
    for name, value in values.items():
        section, key = name.split(".", 1)
        text = json.dumps(value) if isinstance(value, list) else repr(value)
        sections.setdefault(section, []).append(f"{key} = {text}")
    return "".join(
        f"[{s}]\n" + "".join(line + "\n" for line in lines) for s, lines in sections.items()
    )


@cache
def _built_in() -> dict[str, object]:
    """Every setting's built-in value, by full name."""
    schema = json.loads(_SCHEMA.read_text(encoding="utf-8"))
    return {setting["name"]: setting["defaultValue"] for setting in schema["settings"]}


def board_loss_factor() -> float:
    """The built-in board's loss factor: the share of a mode's energy it loses each cycle, over
    2 pi (step 6.4)."""
    value = _built_in()["soundboard.lossFactor"]
    assert isinstance(value, (int, float))
    return float(value)


def hammer_speed(velocity: float) -> float:
    """The hammer's speed for a key struck at `velocity` (0-1, a MIDI velocity over 127), in m/s,
    through the built-in touch: from 0.25 m/s at MIDI velocity 1 (pianissimo, as Goebl, Bresin and
    Galembo measured it, JASA 118(2), 2005) to 6 m/s at 127 (fortissimo, as Boutillon did, JASA
    83(2), 1988), spaced by a constant ratio so each step of velocity adds the same number of
    decibels."""
    x = min(max((velocity * 127.0 - 1.0) / 126.0, 0.0), 1.0)
    return float(0.25 * (6.0 / 0.25) ** x)


def strike(
    strings: Strings, midi: int, pitch: float, velocity: float, rate: float = 48_000.0
) -> dict[int, float]:
    """How loud each partial of `midi`'s string, tuned to `pitch`, rings once the built-in hammer
    has struck it at `velocity` and left: by number, as the bridge hears it (its size times its
    number, the string's slope at the end), for the partials below `rate`'s Nyquist frequency.

    The string is at rest; each mode is a mass mu L / 2 on a spring at its own frequency, pushed by
    the felt's force K x^p as its shape sin(n pi b) at the strike point allows. Worked a microsecond
    at a time (a leapfrog: half a push, each mode's exact free swing, half a push), far finer than
    the engine's steps, and without decay, which the partial tests turn off."""
    hammer = _built_in()

    def at(name: str) -> float:
        curve = hammer[f"hammer.{name}"]
        assert isinstance(curve, list)
        return curve_at(curve, midi)

    mass, stiffness, exponent = at("mass") / 1000, at("feltStiffness"), at("feltExponent")
    position = at("strikePosition")
    b = strings.b(midi, pitch)
    numbers = np.arange(1, 65)
    omega = 2 * math.pi * pitch * numbers * np.sqrt((1 + b * numbers**2) / (1 + b))
    keep = omega < math.pi * rate
    numbers, omega = numbers[keep], omega[keep]
    shape = np.sin(numbers * math.pi * position)
    modal_mass = strings.mu(midi) * strings._curve("length", midi) / 1000 / 2
    step = 1e-6
    turn_cos, turn_sin = np.cos(omega * step), np.sin(omega * step)
    where = np.zeros(len(numbers))
    speed = np.zeros(len(numbers))
    hammer_at, hammer_speed_now, force = 0.0, hammer_speed(velocity), 0.0
    for _ in range(round(0.05 / step)):
        speed += shape * force / modal_mass * step / 2
        hammer_speed_now -= force / mass * step / 2
        where, speed = (
            where * turn_cos + speed / omega * turn_sin,
            -where * omega * turn_sin + speed * turn_cos,
        )
        hammer_at += hammer_speed_now * step
        squash = hammer_at - float(shape @ where)
        force = stiffness * squash**exponent if squash > 0 else 0.0
        speed += shape * force / modal_mass * step / 2
        hammer_speed_now -= force / mass * step / 2
        if squash <= 0 and hammer_speed_now <= 0:
            break
    size = np.hypot(where, speed / omega)
    return {int(n): float(n * s) for n, s in zip(numbers, size, strict=True)}
