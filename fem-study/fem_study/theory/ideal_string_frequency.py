def ideal_string_frequency(wave_speed_m_per_s: float, length_m: float) -> float:
    """The fundamental frequency f0 of the ideal string: the same string with no bending stiffness.

    In hertz. f0 = c / (2L): one half-wavelength fits between the string's ends, so the wave
    speed c (theory/wave_speed.py) over twice the speaking length. A real, stiff string's
    partials sit at n · f0 · √(1 + B n²) instead (theory/stiff_string_partial.py).
    Source: Fletcher and Rossing, "The Physics of Musical Instruments", 2nd ed. (1998), ch. 2.
    """
    return wave_speed_m_per_s / (2 * length_m)
