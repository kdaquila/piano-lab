import numpy as np
from beartype import beartype
from jaxtyping import Float, jaxtyped


@jaxtyped(typechecker=beartype)
def rounded_path(
    vertices_m: Float[np.ndarray, "corners 3"], bend_length_m: float, spacing_m: float
) -> tuple[
    Float[np.ndarray, "samples 3"], Float[np.ndarray, "samples 3"], Float[np.ndarray, " samples"]
]:
    """A path through the corners with each bend rounded, as points, unit tangents and lengths.

    Straight runs join the vertices, and each inner corner of angle θ is replaced by a
    circular arc of length bend_length_m (radius bend_length_m/θ), as a tensioned wire's
    stiffness rounds a bend. The arc would cut inside the corner, into the support there,
    so each inner vertex is first moved outward by the arc's sagitta, R·(1/cos(θ/2) - 1)
    (repeated, as each move turns the neighbouring runs and so the angles):
    the arc's middle then passes through the original vertex. Sampled every spacing_m;
    returns the points, the tangents and the length along the path to each point.
    """
    v = vertices_m.copy()
    for _ in range(50):  # moving one corner turns its neighbours' runs: repeat until settled
        moved = v.copy()
        for i in range(1, len(v) - 1):
            d_in = v[i] - v[i - 1]
            d_out = v[i + 1] - v[i]
            d_in, d_out = d_in / np.linalg.norm(d_in), d_out / np.linalg.norm(d_out)
            theta = float(np.arccos(np.clip(d_in @ d_out, -1, 1)))
            inward = (d_out - d_in) / np.linalg.norm(d_out - d_in)
            radius = bend_length_m / theta
            moved[i] = vertices_m[i] - radius * (1 / np.cos(theta / 2) - 1) * inward
        v = moved

    points, tangents = [v[0]], [(v[1] - v[0]) / np.linalg.norm(v[1] - v[0])]
    for i in range(1, len(v)):
        start = points[-1]
        if i < len(v) - 1:
            d_in = (v[i] - v[i - 1]) / np.linalg.norm(v[i] - v[i - 1])
            d_out = (v[i + 1] - v[i]) / np.linalg.norm(v[i + 1] - v[i])
            theta = float(np.arccos(np.clip(d_in @ d_out, -1, 1)))
            radius = bend_length_m / theta
            cut = radius * np.tan(theta / 2)
            arc_start, arc_end = v[i] - cut * d_in, v[i] + cut * d_out
        else:
            d_in = (v[i] - v[i - 1]) / np.linalg.norm(v[i] - v[i - 1])
            d_out, theta, radius = d_in, 0.0, 0.0  # the path's end: no bend
            arc_start = arc_end = v[i]
        run = float(np.linalg.norm(arc_start - start))
        for t in np.arange(spacing_m, run, spacing_m):
            points.append(start + t * d_in)
            tangents.append(d_in)
        points.append(arc_start)
        tangents.append(d_in)
        if i < len(v) - 1:
            inward = (d_out - d_in) / np.linalg.norm(d_out - d_in)
            centre = v[i] + (radius / np.cos(theta / 2)) * inward
            steps = max(int(np.ceil(bend_length_m / spacing_m)), 2)
            normal = np.cross(d_in, d_out) / np.linalg.norm(np.cross(d_in, d_out))
            offset = arc_start - centre
            for k in range(1, steps + 1):
                phi = theta * k / steps
                rotated = (
                    offset * np.cos(phi)
                    + np.cross(normal, offset) * np.sin(phi)
                    + normal * (normal @ offset) * (1 - np.cos(phi))
                )
                tangent = np.cross(normal, rotated)
                points.append(centre + rotated)
                tangents.append(tangent / np.linalg.norm(tangent))
            points[-1] = arc_end
    p, t = np.array(points), np.array(tangents)
    lengths = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(p, axis=0), axis=1))])
    return p, t, lengths
