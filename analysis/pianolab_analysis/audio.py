"""Reading sound: a WAV or AIFF file as floating-point samples, each ear's and their sum."""

import warnings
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
    with warnings.catch_warnings():
        # bitKlavier's files carry chunks it doesn't know, which hold no sound.
        warnings.simplefilter("ignore", wavfile.WavFileWarning)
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


def _extended(raw: bytes) -> float:
    """An 80-bit IEEE 754 extended-precision float (AIFF's sample rate), big-endian."""
    exponent = int.from_bytes(raw[:2], "big")
    mantissa = int.from_bytes(raw[2:10], "big")
    sign = -1.0 if exponent & 0x8000 else 1.0
    exponent &= 0x7FFF
    if exponent == 0 and mantissa == 0:
        return 0.0
    return sign * mantissa * 2.0 ** (exponent - 16383 - 63)


def read_aiff(path: Path) -> Audio:
    """Reads an uncompressed AIFF file (as the University of Iowa's recordings are), as `read_wav`
    reads a WAV: integers scaled to ±1, the first channel the left ear and the second the right."""
    data = path.read_bytes()
    if len(data) < 12 or data[:4] != b"FORM" or data[8:12] != b"AIFF":
        raise ValueError("not an AIFF file")
    channels = bits = 0
    rate = 0.0
    frames = 0
    sound: bytes | None = None
    at = 12
    while at + 8 <= len(data):
        kind = data[at : at + 4]
        size = int.from_bytes(data[at + 4 : at + 8], "big")
        body = data[at + 8 : at + 8 + size]
        if kind == b"COMM":
            channels = int.from_bytes(body[0:2], "big")
            frames = int.from_bytes(body[2:6], "big")
            bits = int.from_bytes(body[6:8], "big")
            rate = _extended(body[8:18])
        elif kind == b"SSND":
            offset = int.from_bytes(body[0:4], "big")
            sound = body[8 + offset :]
        at += 8 + size + (size % 2)
    if sound is None or channels < 1 or bits not in (8, 16, 24, 32) or rate <= 0.0:
        raise ValueError("no sound in it that can be read")
    width = bits // 8
    count = min(frames * channels, len(sound) // width)
    raw = np.frombuffer(sound[: count * width], dtype=np.uint8).reshape(-1, width)
    # Big-endian, signed: widen each to 32 bits, then shift the sign into place.
    value = np.zeros(len(raw), dtype=np.int64)
    for byte in range(width):
        value = (value << 8) | raw[:, byte].astype(np.int64)
    value = np.where(value >= 1 << (bits - 1), value - (1 << bits), value)
    samples = (value.astype(np.float64) / float(1 << (bits - 1))).reshape(-1, channels)
    if channels == 1:
        return Audio(samples=samples[:, 0], rate=round(rate))
    left = samples[:, 0]
    right = samples[:, 1]
    return Audio(samples=samples.mean(axis=1), rate=round(rate), left=left, right=right)


def read_audio(path: Path) -> Audio:
    """Reads a WAV or an AIFF file, by its suffix."""
    if path.suffix.lower() in (".aif", ".aiff"):
        return read_aiff(path)
    return read_wav(path)
