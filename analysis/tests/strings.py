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
