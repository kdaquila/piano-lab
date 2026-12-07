"""Reading sound: a WAV file as floating-point samples, each ear's and their sum."""

from dataclasses import dataclass
from pathlib import Path

import numpy as np
from numpy.typing import NDArray
from scipy.io import wavfile

type Samples = NDArray[np.float64]


@dataclass(frozen=True)
class Audio:
    """Samples, full scale at ±1, and their sample rate in hertz.

    `samples` is what's measured: the two ears' sum, halved (their mean), so a sound alike in both
    measures as it does in either. `left` and `right` are each ear's own; a mono file's are its
    one channel.
    """

    samples: Samples
    rate: int
    left: Samples | None = None
    right: Samples | None = None

    @property
    def ears(self) -> tuple[Samples, Samples]:
        """The left and right ears' samples."""
        left = self.samples if self.left is None else self.left
        right = self.samples if self.right is None else self.right
        return left, right

    @property
    def duration(self) -> float:
        """The length in seconds."""
        return len(self.samples) / self.rate


def read_wav(path: Path) -> Audio:
    """Reads a WAV file: integer formats are scaled to ±1. A stereo file's first channel is the
    left ear and its second the right; more channels are all averaged into what's measured."""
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
        left = samples[:, 0]
        right = samples[:, 1] if samples.shape[1] > 1 else left
        return Audio(samples=samples.mean(axis=1), rate=int(rate), left=left, right=right)
    return Audio(samples=samples, rate=int(rate))
