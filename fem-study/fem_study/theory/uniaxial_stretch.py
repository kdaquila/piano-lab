import math


def uniaxial_stretch(
    tension_n: float, area_m2: float, lame_lambda_pa: float, shear_modulus_pa: float
) -> tuple[float, float]:
    """The stretch that gives a wire this tension, and how much it thins: (ε, thinning).

    For the St Venant–Kirchhoff material pulled along x with free sides: Green–Lagrange
    strains Eₓₓ = a = ((1 + ε)² - 1)/2 and E_yy = E_zz = b = -λa / (2(λ + μ)) (no sideways
    stress), so Sₓₓ = λ(a + 2b) + 2μa and the tension is T = (1 + ε)·Sₓₓ·A. Solved for ε by
    Newton's method from ε = T/(EA). thinning = √(1 + 2b), the factor the sides shrink by.
    Middle C: ε ≈ 0.4584%, a little under T/(EA) = 0.4615%, as the steel stiffens slightly.
    Source: Bonet and Wood (2008), equations 3.15, 5.33 and 6.21.
    """
    lam, mu = lame_lambda_pa, shear_modulus_pa
    young = mu * (3 * lam + 2 * mu) / (lam + mu)
    strain = tension_n / (young * area_m2)
    for _ in range(50):
        a = ((1 + strain) ** 2 - 1) / 2
        b = -lam * a / (2 * (lam + mu))
        pulled = (1 + strain) * (lam * (a + 2 * b) + 2 * mu * a) * area_m2
        step = 1e-9
        a2 = ((1 + strain + step) ** 2 - 1) / 2
        b2 = -lam * a2 / (2 * (lam + mu))
        pulled2 = (1 + strain + step) * (lam * (a2 + 2 * b2) + 2 * mu * a2) * area_m2
        strain -= (pulled - tension_n) / ((pulled2 - pulled) / step)
    a = ((1 + strain) ** 2 - 1) / 2
    return strain, math.sqrt(1 + 2 * (-lam * a / (2 * (lam + mu))))
