#include <pianolab/fem/banded.hpp>
#include <pianolab/fem/eigen.hpp>
#include <pianolab/fem/plate.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>

namespace pianolab::fem {

namespace {

using Matrix3 = std::array<std::array<double, 3>, 3>;

/// A layer's in-plane stiffness (plane stress) in the plate's axes: its own, turned by its grain.
Matrix3 turnedStiffness(const Wood& wood, double angle) {
    const double nu21 = wood.poisson * wood.acrossGrain / wood.alongGrain;
    const double denominator = 1.0 - (wood.poisson * nu21);
    const double q11 = wood.alongGrain / denominator;
    const double q22 = wood.acrossGrain / denominator;
    const double q12 = wood.poisson * wood.acrossGrain / denominator;
    const double q66 = wood.shear;
    const double c = std::cos(angle);
    const double s = std::sin(angle);
    const double c2 = c * c;
    const double s2 = s * s;
    Matrix3 q{};
    q[0][0] = (q11 * c2 * c2) + (2.0 * (q12 + (2.0 * q66)) * s2 * c2) + (q22 * s2 * s2);
    q[0][1] = ((q11 + q22 - (4.0 * q66)) * s2 * c2) + (q12 * ((s2 * s2) + (c2 * c2)));
    q[1][1] = (q11 * s2 * s2) + (2.0 * (q12 + (2.0 * q66)) * s2 * c2) + (q22 * c2 * c2);
    q[0][2] = ((q11 - q12 - (2.0 * q66)) * s * c2 * c) + ((q12 - q22 + (2.0 * q66)) * s2 * s * c);
    q[1][2] = ((q11 - q12 - (2.0 * q66)) * s2 * s * c) + ((q12 - q22 + (2.0 * q66)) * s * c2 * c);
    q[2][2] = ((q11 + q22 - (2.0 * q12) - (2.0 * q66)) * s2 * c2) + (q66 * ((s2 * s2) + (c2 * c2)));
    q[1][0] = q[0][1];
    q[2][0] = q[0][2];
    q[2][1] = q[1][2];
    return q;
}

Matrix3 inverse(const Matrix3& a) {
    const double det = (a[0][0] * ((a[1][1] * a[2][2]) - (a[1][2] * a[2][1]))) -
                       (a[0][1] * ((a[1][0] * a[2][2]) - (a[1][2] * a[2][0]))) +
                       (a[0][2] * ((a[1][0] * a[2][1]) - (a[1][1] * a[2][0])));
    Matrix3 r{};
    r[0][0] = ((a[1][1] * a[2][2]) - (a[1][2] * a[2][1])) / det;
    r[0][1] = ((a[0][2] * a[2][1]) - (a[0][1] * a[2][2])) / det;
    r[0][2] = ((a[0][1] * a[1][2]) - (a[0][2] * a[1][1])) / det;
    r[1][0] = ((a[1][2] * a[2][0]) - (a[1][0] * a[2][2])) / det;
    r[1][1] = ((a[0][0] * a[2][2]) - (a[0][2] * a[2][0])) / det;
    r[1][2] = ((a[0][2] * a[1][0]) - (a[0][0] * a[1][2])) / det;
    r[2][0] = ((a[1][0] * a[2][1]) - (a[1][1] * a[2][0])) / det;
    r[2][1] = ((a[0][1] * a[2][0]) - (a[0][0] * a[2][1])) / det;
    r[2][2] = ((a[0][0] * a[1][1]) - (a[0][1] * a[1][0])) / det;
    return r;
}

Matrix3 product(const Matrix3& a, const Matrix3& b) {
    Matrix3 r{};
    for (std::size_t i = 0; i < 3; ++i) {
        for (std::size_t j = 0; j < 3; ++j) {
            for (std::size_t k = 0; k < 3; ++k) {
                r[i][j] += a[i][k] * b[k][j];
            }
        }
    }
    return r;
}

/// Shear correction for a plate's transverse shear.
constexpr double shearCorrection = 5.0 / 6.0;

/// The four nodes' places in the element's own coordinates (r, s), counterclockwise.
constexpr std::array<double, 4> nodeR{-1.0, 1.0, 1.0, -1.0};
constexpr std::array<double, 4> nodeS{-1.0, -1.0, 1.0, 1.0};

/// Each node's shape function, and its slopes in r and s, at (r, s).
struct Shape {
    std::array<double, 4> n{};
    std::array<double, 4> dr{};
    std::array<double, 4> ds{};
};

Shape shapeAt(double r, double s) noexcept {
    Shape shape;
    for (std::size_t i = 0; i < 4; ++i) {
        shape.n[i] = 0.25 * (1.0 + (r * nodeR[i])) * (1.0 + (s * nodeS[i]));
        shape.dr[i] = 0.25 * nodeR[i] * (1.0 + (s * nodeS[i]));
        shape.ds[i] = 0.25 * nodeS[i] * (1.0 + (r * nodeR[i]));
    }
    return shape;
}

/// An element's corners.
using Corners = std::array<Point, 4>;

/// The Jacobian [[x_r, y_r], [x_s, y_s]] at a point whose shape is `shape`.
struct Jacobian {
    double xr = 0.0;
    double yr = 0.0;
    double xs = 0.0;
    double ys = 0.0;
    [[nodiscard]] double det() const noexcept { return (xr * ys) - (yr * xs); }
};

Jacobian jacobianAt(const Corners& corners, const Shape& shape) noexcept {
    Jacobian j;
    for (std::size_t i = 0; i < 4; ++i) {
        j.xr += shape.dr[i] * corners[i].x;
        j.yr += shape.dr[i] * corners[i].y;
        j.xs += shape.ds[i] * corners[i].x;
        j.ys += shape.ds[i] * corners[i].y;
    }
    return j;
}

/// An element's 12 unknowns, node by node: w, beta_x, beta_y.
using Row = std::array<double, 12>;

/// The covariant shear strains gamma_rz and gamma_sz at (r, s), as rows over the unknowns:
/// gamma_r = w_r + beta . x_r, likewise for s.
std::array<Row, 2> covariantShear(const Corners& corners, double r, double s) {
    const Shape shape = shapeAt(r, s);
    const Jacobian j = jacobianAt(corners, shape);
    std::array<Row, 2> rows{};
    for (std::size_t i = 0; i < 4; ++i) {
        rows[0][(3 * i) + 0] = shape.dr[i];
        rows[0][(3 * i) + 1] = shape.n[i] * j.xr;
        rows[0][(3 * i) + 2] = shape.n[i] * j.yr;
        rows[1][(3 * i) + 0] = shape.ds[i];
        rows[1][(3 * i) + 1] = shape.n[i] * j.xs;
        rows[1][(3 * i) + 2] = shape.n[i] * j.ys;
    }
    return rows;
}

/// One element's stiffness (12 x 12) and lumped mass (12), integrated at 2 x 2 Gauss points.
struct ElementMatrices {
    std::array<std::array<double, 12>, 12> stiffness{};
    std::array<double, 12> mass{};
};

ElementMatrices elementMatrices(const Corners& corners,
                                const std::function<Section(Point)>& sectionAt) {
    ElementMatrices m;
    // MITC4's tying points: gamma_rz at A (0, 1) and C (0, -1), gamma_sz at D (1, 0), B (-1, 0).
    const auto tieA = covariantShear(corners, 0.0, 1.0)[0];
    const auto tieC = covariantShear(corners, 0.0, -1.0)[0];
    const auto tieD = covariantShear(corners, 1.0, 0.0)[1];
    const auto tieB = covariantShear(corners, -1.0, 0.0)[1];
    const double g = 1.0 / std::numbers::sqrt3;
    for (const double r : {-g, g}) {
        for (const double s : {-g, g}) {
            const Shape shape = shapeAt(r, s);
            const Jacobian j = jacobianAt(corners, shape);
            const double det = j.det();
            // d/dx and d/dy of each shape function: [x; y] = J^-1 [r; s].
            std::array<double, 4> nx{};
            std::array<double, 4> ny{};
            for (std::size_t i = 0; i < 4; ++i) {
                nx[i] = ((j.ys * shape.dr[i]) - (j.yr * shape.ds[i])) / det;
                ny[i] = ((-j.xs * shape.dr[i]) + (j.xr * shape.ds[i])) / det;
            }
            Point at;
            for (std::size_t i = 0; i < 4; ++i) {
                at.x += shape.n[i] * corners[i].x;
                at.y += shape.n[i] * corners[i].y;
            }
            const Section section = sectionAt(at);

            // Curvatures: kxx = bx_x, kyy = by_y, kxy = bx_y + by_x.
            std::array<Row, 3> bend{};
            for (std::size_t i = 0; i < 4; ++i) {
                bend[0][(3 * i) + 1] = nx[i];
                bend[1][(3 * i) + 2] = ny[i];
                bend[2][(3 * i) + 1] = ny[i];
                bend[2][(3 * i) + 2] = nx[i];
            }
            // Shear: the tied covariant strains, interpolated, turned to x and y.
            std::array<Row, 2> shear{};
            for (std::size_t k = 0; k < 12; ++k) {
                const double gr = (0.5 * (1.0 + s) * tieA[k]) + (0.5 * (1.0 - s) * tieC[k]);
                const double gs = (0.5 * (1.0 + r) * tieD[k]) + (0.5 * (1.0 - r) * tieB[k]);
                shear[0][k] = ((j.ys * gr) - (j.yr * gs)) / det;
                shear[1][k] = ((-j.xs * gr) + (j.xr * gs)) / det;
            }
            const auto& d = section.bending;
            const std::array<std::array<double, 3>, 3> dm{
                {{d[0], d[1], d[2]}, {d[1], d[3], d[4]}, {d[2], d[4], d[5]}}};
            const auto& sh = section.shear;
            const std::array<std::array<double, 2>, 2> sm{{{sh[0], sh[1]}, {sh[1], sh[2]}}};
            const double weight = std::abs(det);
            for (std::size_t a = 0; a < 12; ++a) {
                std::array<double, 3> db{};
                for (std::size_t p = 0; p < 3; ++p) {
                    for (std::size_t q = 0; q < 3; ++q) {
                        db[p] += dm[p][q] * bend[q][a];
                    }
                }
                std::array<double, 2> sb{};
                for (std::size_t p = 0; p < 2; ++p) {
                    for (std::size_t q = 0; q < 2; ++q) {
                        sb[p] += sm[p][q] * shear[q][a];
                    }
                }
                for (std::size_t b = 0; b < 12; ++b) {
                    double k = 0.0;
                    for (std::size_t p = 0; p < 3; ++p) {
                        k += bend[p][b] * db[p];
                    }
                    for (std::size_t p = 0; p < 2; ++p) {
                        k += shear[p][b] * sb[p];
                    }
                    m.stiffness[b][a] += k * weight;
                }
            }
            for (std::size_t i = 0; i < 4; ++i) {
                const double share = shape.n[i] * weight;
                m.mass[(3 * i) + 0] += share * section.mass;
                m.mass[(3 * i) + 1] += share * section.rotaryInertia;
                m.mass[(3 * i) + 2] += share * section.rotaryInertia;
            }
        }
    }
    return m;
}

/// A beam's stiffness and lumped mass over its two nodes' unknowns (w, beta_x, beta_y each).
struct BeamMatrices {
    std::array<std::array<double, 6>, 6> stiffness{};
    std::array<double, 6> mass{};
};

BeamMatrices beamMatrices(Point from, Point to, const Beam& beam) {
    BeamMatrices m;
    const double dx = to.x - from.x;
    const double dy = to.y - from.y;
    const double length = std::hypot(dx, dy);
    if (length <= 0.0) {
        return m;
    }
    // Its slope along it, w_e, is -(beta . e) (the plate's shear strain is w_x + beta_x).
    const double ex = dx / length;
    const double ey = dy / length;
    // Its unknowns (w1, slope1, w2, slope2, twist1, twist2) from the nodes': its twist is its
    // slope across it, -(beta . n), n = (-e_y, e_x).
    std::array<std::array<double, 6>, 6> t{};
    t[0][0] = 1.0;
    t[1][1] = -ex;
    t[1][2] = -ey;
    t[2][3] = 1.0;
    t[3][4] = -ex;
    t[3][5] = -ey;
    t[4][1] = ey;
    t[4][2] = -ex;
    t[5][4] = ey;
    t[5][5] = -ex;
    const double l = length;
    const double c = beam.bending / (l * l * l);
    const double g = beam.twisting / l;
    std::array<std::array<double, 6>, 6> k{};
    const std::array<std::array<double, 4>, 4> hermite{
        {{12.0, 6.0 * l, -12.0, 6.0 * l},
         {6.0 * l, 4.0 * l * l, -6.0 * l, 2.0 * l * l},
         {-12.0, -6.0 * l, 12.0, -6.0 * l},
         {6.0 * l, 2.0 * l * l, -6.0 * l, 4.0 * l * l}}};
    for (std::size_t p = 0; p < 4; ++p) {
        for (std::size_t q = 0; q < 4; ++q) {
            k[p][q] = c * hermite[p][q];
        }
    }
    k[4][4] = g;
    k[4][5] = -g;
    k[5][4] = -g;
    k[5][5] = g;
    for (std::size_t a = 0; a < 6; ++a) {
        for (std::size_t b = 0; b < 6; ++b) {
            double sum = 0.0;
            for (std::size_t p = 0; p < 6; ++p) {
                for (std::size_t q = 0; q < 6; ++q) {
                    sum += t[p][a] * k[p][q] * t[q][b];
                }
            }
            m.stiffness[a][b] = sum;
        }
    }
    m.mass[0] = beam.mass * length / 2.0;
    m.mass[3] = beam.mass * length / 2.0;
    return m;
}

/// Marks a free unknown with no number yet, or a held one.
constexpr auto held = static_cast<std::size_t>(-1);

} // namespace

Section sectionOf(std::span<const Layer> layers) {
    Matrix3 a{};
    Matrix3 b{};
    Matrix3 d{};
    Section section;
    double firstMoment = 0.0;
    for (const Layer& layer : layers) {
        const Matrix3 q = turnedStiffness(layer.wood, layer.grainAngle);
        const double t1 = layer.top - layer.bottom;
        const double t2 = ((layer.top * layer.top) - (layer.bottom * layer.bottom)) / 2.0;
        const double t3 =
            ((layer.top * layer.top * layer.top) - (layer.bottom * layer.bottom * layer.bottom)) /
            3.0;
        for (std::size_t i = 0; i < 3; ++i) {
            for (std::size_t j = 0; j < 3; ++j) {
                a[i][j] += q[i][j] * t1;
                b[i][j] += q[i][j] * t2;
                d[i][j] += q[i][j] * t3;
            }
        }
        const double c = std::cos(layer.grainAngle);
        const double s = std::sin(layer.grainAngle);
        const double g13 = layer.wood.shearAlongThickness;
        const double g23 = layer.wood.shearAcrossThickness;
        section.shear[0] += shearCorrection * t1 * ((g13 * c * c) + (g23 * s * s));
        section.shear[1] += shearCorrection * t1 * (g13 - g23) * c * s;
        section.shear[2] += shearCorrection * t1 * ((g13 * s * s) + (g23 * c * c));
        section.mass += layer.wood.density * t1;
        firstMoment += layer.wood.density * t2;
    }
    if (section.mass <= 0.0) {
        return section;
    }
    // Free to stretch, the plate bends about the surface where it doesn't: D* = D - B A^-1 B.
    const Matrix3 bab = product(b, product(inverse(a), b));
    section.bending = {d[0][0] - bab[0][0], d[0][1] - bab[0][1], d[0][2] - bab[0][2],
                       d[1][1] - bab[1][1], d[1][2] - bab[1][2], d[2][2] - bab[2][2]};
    const double centre = firstMoment / section.mass;
    for (const Layer& layer : layers) {
        const double top = layer.top - centre;
        const double bottom = layer.bottom - centre;
        section.rotaryInertia +=
            layer.wood.density * ((top * top * top) - (bottom * bottom * bottom)) / 3.0;
    }
    return section;
}

std::optional<PlateModes> plateModes(const Plate& plate, double maxFrequency, std::size_t maxModes,
                                     const std::stop_token& stop) {
    // Number the free unknowns node by node.
    std::vector<std::size_t> number(plate.nodes.size() * 3, held);
    std::size_t unknowns = 0;
    for (std::size_t node = 0; node < plate.nodes.size(); ++node) {
        const unsigned holds = plate.holds[node];
        const std::array<unsigned, 3> bits{holdDeflection, holdRotationX, holdRotationY};
        for (std::size_t k = 0; k < 3; ++k) {
            if ((holds & bits[k]) == 0) {
                number[(3 * node) + k] = unknowns++;
            }
        }
    }
    std::size_t bandwidth = 0;
    for (const auto& element : plate.elements) {
        std::size_t low = held;
        std::size_t high = 0;
        for (const std::size_t node : element) {
            for (std::size_t k = 0; k < 3; ++k) {
                const std::size_t u = number[(3 * node) + k];
                if (u != held) {
                    low = std::min(low, u);
                    high = std::max(high, u);
                }
            }
        }
        if (low != held) {
            bandwidth = std::max(bandwidth, high - low);
        }
    }
    for (const Beam& beam : plate.beams) {
        std::size_t low = held;
        std::size_t high = 0;
        for (const std::size_t node : {beam.from, beam.to}) {
            for (std::size_t k = 0; k < 3; ++k) {
                const std::size_t u = number[(3 * node) + k];
                if (u != held) {
                    low = std::min(low, u);
                    high = std::max(high, u);
                }
            }
        }
        if (low != held) {
            bandwidth = std::max(bandwidth, high - low);
        }
    }

    BandedMatrix stiffness(unknowns, bandwidth);
    std::vector<double> mass(unknowns, 0.0);
    for (const auto& element : plate.elements) {
        const Corners corners{plate.nodes[element[0]], plate.nodes[element[1]],
                              plate.nodes[element[2]], plate.nodes[element[3]]};
        const ElementMatrices m = elementMatrices(corners, plate.section);
        for (std::size_t a = 0; a < 12; ++a) {
            const std::size_t ua = number[(3 * element[a / 3]) + (a % 3)];
            if (ua == held) {
                continue;
            }
            mass[ua] += m.mass[a];
            for (std::size_t b = 0; b <= a; ++b) {
                const std::size_t ub = number[(3 * element[b / 3]) + (b % 3)];
                if (ub == held) {
                    continue;
                }
                // Each pair once: the band holds (i, j) and (j, i) in one place.
                stiffness.add(ua, ub, m.stiffness[a][b]);
            }
        }
    }
    for (const Beam& beam : plate.beams) {
        const BeamMatrices m = beamMatrices(plate.nodes[beam.from], plate.nodes[beam.to], beam);
        const std::array<std::size_t, 2> ends{beam.from, beam.to};
        for (std::size_t a = 0; a < 6; ++a) {
            const std::size_t ua = number[(3 * ends[a / 3]) + (a % 3)];
            if (ua == held) {
                continue;
            }
            mass[ua] += m.mass[a];
            for (std::size_t b = 0; b <= a; ++b) {
                const std::size_t ub = number[(3 * ends[b / 3]) + (b % 3)];
                if (ub != held) {
                    stiffness.add(ua, ub, m.stiffness[a][b]);
                }
            }
        }
    }
    for (const Support& support : plate.supports) {
        const std::size_t w = number[3 * support.node];
        if (w != held) {
            stiffness.add(w, w, support.deflection);
            mass[w] += support.mass;
        }
        // The tilt across `axis`: the rotation's part along the direction across it.
        const std::array<double, 2> acrossAxis{-std::sin(support.axis), std::cos(support.axis)};
        for (std::size_t i = 0; i < 2; ++i) {
            const std::size_t ui = number[(3 * support.node) + 1 + i];
            for (std::size_t j = 0; j <= i; ++j) {
                const std::size_t uj = number[(3 * support.node) + 1 + j];
                if (ui != held && uj != held) {
                    stiffness.add(ui, uj, support.tilt * acrossAxis[i] * acrossAxis[j]);
                }
            }
        }
    }

    const double omega = 2.0 * std::numbers::pi * maxFrequency;
    auto pairs = lowestEigenpairs(stiffness, mass, omega * omega, maxModes, stop);
    if (!pairs) {
        return std::nullopt;
    }
    PlateModes modes;
    for (std::size_t m = 0; m < pairs->values.size(); ++m) {
        modes.frequencies.push_back(std::sqrt(std::max(pairs->values[m], 0.0)) /
                                    (2.0 * std::numbers::pi));
        std::vector<double> shape(plate.nodes.size(), 0.0);
        for (std::size_t node = 0; node < plate.nodes.size(); ++node) {
            const std::size_t u = number[3 * node];
            if (u != held) {
                shape[node] = pairs->vectors[m][u];
            }
        }
        modes.shapes.push_back(std::move(shape));
    }
    return modes;
}

} // namespace pianolab::fem
