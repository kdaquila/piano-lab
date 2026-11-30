"""Reading sound: a WAV file as mono floating-point samples."""

from dataclasses import dataclass
from pathlib import Path

import numpy as np
from numpy.typing import NDArray
from scipy.io import wavfile

type Samples = NDArray[np.float64]


@dataclass(frozen=True)
class Audio:
    """Mono samples, full scale at ±1, and their sample rate in hertz."""

    samples: Samples
    rate: int

    @property
    def duration(self) -> float:
        """The length in seconds."""
        return len(self.samples) / self.rate


def read_wav(path: Path) -> Audio:
    """Reads a WAV file: integer formats are scaled to ±1, and channels are averaged to mono."""
    rate, data = wavfile.read(path)
    samples = np.asarray(data)
    if np.issubdtype(samples.dtype, np.integer):
        full_scale = float(np.iinfo(samples.dtype).max) + 1.0
        if samples.dtype == np.uint8:  # 8-bit WAV is unsigned, centred on 128
            samples = samples.astype(np.float64) - 128.0
            full_scale = 128.0
        samples = samples.astype(np.float64) / full_scale
    samples = samples.astype(np.float64)
    if samples.ndim == 2:
        samples = samples.mean(axis=1)
    return Audio(samples=samples, rate=int(rate))
