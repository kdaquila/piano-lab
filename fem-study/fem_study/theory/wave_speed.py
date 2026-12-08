import math


def wave_speed(tension_n: float, linear_density_kg_per_m: float) -> float:
    """The speed c at which a transverse wave runs along an ideal string, in metres per second.

    c = √(T / μ): tension pulls the string straight again, its mass per metre resists moving.
    Source: Fletcher and Rossing, "The Physics of Musical Instruments", 2nd ed. (1998), ch. 2.
    """
    return math.sqrt(tension_n / linear_density_kg_per_m)
