#include "SphericalSpace.h"

#include <array>
#include <cmath>
#include <limits>

namespace gd {

namespace {

using Limits = std::numeric_limits<ld>;
constexpr int bits = Limits::digits;
constexpr int minOrder = Limits::min_exponent + 2 * bits + 3;
const ld small = std::sqrt(Limits::min());
const ld large = std::sqrt(Limits::max());
const ld minFactor = std::scalbn(small, bits + 2);
// Запас под сумму до INT32_MAX произведений и поправку округления.
const ld maxFactor = std::scalbn(large, -18);
const ld pi = std::acos(-1.0L);

struct Sum {
        ld value = 0, correction = 0;

        void add(ld x) {
                ld next = value + x;
                correction += std::abs(value) >= std::abs(x) ? (value - next) + x : (x - next) + value;
                value = next;
        }

        void addProduct(ld a, ld b) {
                ld w = a * b;
                add(w);
                add(std::fma(a, b, -w));
        }

        ld result() const { return value + correction; }
};

ld maxAbs(const Pt& v) {
        ld res = 0;
        for (ld x : v) {
                if (!std::isfinite(x)) return Limits::infinity();
                res = std::max(res, std::abs(x));
        }
        return res;
}

ld scaledNorm(const Pt& v, ld scale) {
        if (scale == 0) return 0;
        Sum sum;
        for (ld x : v) {
                ld q = x / scale;
                sum.add(q * q);
        }
        return std::sqrt(sum.result());
}

ld length(const Pt& v) {
        ld scale = maxAbs(v);
        return scale * scaledNorm(v, scale);
}

void normalize(Pt& v) {
        ld scale = maxAbs(v);
        if (scale == 0 || !std::isfinite(scale)) throw SpaceError("spherical: invalid direction");
        ld len = scaledNorm(v, scale);
        for (ld& x : v) x = (x / scale) / len;
}

int exponent(ld x) {
        int e;
        std::frexp(x, &e);
        return e;
}

// Общий порядок выбирается до умножения, в том числе для взаимно сокращающихся слагаемых.
ld scaledDot(const Pt& a, const Pt& b, bool strict) {
        int lo = Limits::max_exponent * 2, hi = Limits::min_exponent * 2 - 2 * bits;
        for (size_t i = 0; i < a.size(); i++) {
                if (a[i] == 0 || b[i] == 0) continue;
                int e = exponent(a[i]) + exponent(b[i]);
                lo = std::min(lo, e);
                hi = std::max(hi, e);
        }
        if (lo > hi) return 0;
        int order = 0;
        if (lo < minOrder || hi > Limits::max_exponent - std::ceil(std::log2(ld(a.size()))) - 2)
                order = hi;
        if (strict && lo - order < minOrder) throw SpaceError("tangentProd: exponent range too wide");

        Sum sum;
        for (size_t i = 0; i < a.size(); i++) {
                if (a[i] == 0 || b[i] == 0) continue;
                int ea, eb;
                ld x = std::frexp(a[i], &ea), y = std::frexp(b[i], &eb);
                int e = ea + eb - order;
                if (e >= minOrder) sum.addProduct(std::scalbn(x, e), y);
        }
        ld res = std::scalbn(sum.result(), order);
        if (!std::isfinite(res)) throw SpaceError("spherical: dot product overflow");
        return res;
}

ld dot(const Pt& a, const Pt& b, bool strict = false) {
        Sum sum;
        for (size_t i = 0; i < a.size(); i++) {
                ld x = std::abs(a[i]), y = std::abs(b[i]);
                if (x == 0 || y == 0) continue;
                if (x < minFactor || y < minFactor || x > maxFactor || y > maxFactor)
                        return scaledDot(a, b, strict);
                sum.addProduct(a[i], b[i]);
        }
        return sum.result();
}

void project(const Pt& a, Pt& v) {
        ld radial = dot(a, v) / dot(a, a);
        for (size_t i = 0; i < a.size(); i++) v[i] = std::fma(-radial, a[i], v[i]);
}

// Определитель Кэхэна. Остаток округления bc восстанавливается через fma.
ld det2(ld a, ld b, ld c, ld d) {
        ld w = b * c;
        return std::fma(a, d, -w) + std::fma(-b, c, w);
}

struct Minor {
        ld value;
        int order;
};

Minor minor2(ld a, ld b, ld c, ld d) {
        if (a == 0 || d == 0) a = d = 0;
        if (b == 0 || c == 0) b = c = 0;
        if ((a == 0 || (std::abs(a) >= minFactor && std::abs(d) >= minFactor)) &&
            (b == 0 || (std::abs(b) >= minFactor && std::abs(c) >= minFactor)))
                return {det2(a, b, c, d), 0};

        int ea, eb, ec, ed;
        a = std::frexp(a, &ea);
        b = std::frexp(b, &eb);
        c = std::frexp(c, &ec);
        d = std::frexp(d, &ed);
        int e = ea + ed, f = eb + ec;
        int order = a == 0 ? f : b == 0 ? e : std::max(e, f);
        a = a == 0 || order - e > bits + 3 ? 0 : std::scalbn(a, e - order);
        b = b == 0 || order - f > bits + 3 ? 0 : std::scalbn(b, f - order);
        return {det2(a, b, c, d), order};
}

struct Arc {
        ld sine, cosine;
        Pt direction;

        ld angle() const {
                if (sine == 0 && cosine > 0 && !direction.empty())
                        throw SpaceError("spherical: angle underflow");
                return std::atan2(sine, cosine);
        }
};

Arc arc(const Pt& a, const Pt& b, ld na, ld nb, bool needDirection) {
        size_t k = 0;
        for (size_t i = 1; i < a.size(); i++)
                if (std::abs(a[i]) > std::abs(a[k])) k = i;

        // r = a[k] b - b[k] a. После проекции остаётся a[k] P_a(b).
        Pt r(a.size());
        std::vector<int> orders;
        int j = std::numeric_limits<int>::min();
        for (size_t i = 0; i < a.size(); i++) {
                Minor m = minor2(a[k], b[k], a[i], b[i]);
                r[i] = m.value;
                if (m.value == 0) continue;
                if (m.order != 0) {
                        if (orders.empty()) orders.resize(a.size());
                        orders[i] = m.order;
                }
                j = std::max(j, m.order + exponent(m.value));
        }
        if (j == std::numeric_limits<int>::min())
                return {0, std::signbit(a[k]) == std::signbit(b[k]) ? 1.0L : -1.0L, {}};

        for (size_t i = 0; i < a.size(); i++)
                r[i] = std::scalbn(r[i], (orders.empty() ? 0 : orders[i]) - j);
        project(a, r);
        ld len = length(r);
        ld sine = std::scalbn(len / (std::abs(a[k]) * nb), j);
        ld cosine = dot(a, b) / (na * nb);
        if (needDirection) {
                ld signedLen = std::copysign(len, a[k]);
                for (ld& x : r) x /= signedLen;
                project(a, r);
                normalize(r);
        }
        return {sine, cosine, std::move(r)};
}

int tangentScale(ld scale) {
        return scale < small || scale > large ? exponent(scale) : 0;
}

Pt scaledProjection(const Pt& a, const Pt& v, int j) {
        Pt res = v;
        if (j != 0) for (ld& x : res) x = std::scalbn(x, -j);
        project(a, res);
        return res;
}

} // namespace

SphericalSpace::SphericalSpace(int32_t dim) {
        if (dim < 1 || dim == std::numeric_limits<int32_t>::max())
                throw SpaceError("spherical: invalid dimension");
        _dim = dim + 1;
}

std::string SphericalSpace::name() const { return "spherical"; }

int32_t SphericalSpace::dimension() const noexcept { return _dim; }

ld SphericalSpace::tolerance() const {
        ld error = _dim * Limits::epsilon();
        return 16 * error / (1 - error);
}

ld SphericalSpace::pointNorm(const Pt& a) const {
        if (a.size() != size_t(_dim)) return 0;
        ld scale = maxAbs(a);
        if (scale > 1 + tolerance()) return 0;
        ld len = scale * scaledNorm(a, scale);
        return std::abs(len - 1) <= tolerance() ? len : 0;
}

bool SphericalSpace::isValid(const Pt& a) const {
        return pointNorm(a) != 0;
}

ld SphericalSpace::norm(const Pt& vec) const {
        if (vec.size() != size_t(_dim)) throw SpaceError("spherical norm: wrong dimension");
        ld res = length(vec);
        if (!std::isfinite(res)) throw SpaceError("spherical norm: invalid length");
        return res;
}

ld SphericalSpace::checkTangent(const Pt& a, const Pt& v) const {
        if (v.size() != size_t(_dim)) throw SpaceError("spherical: wrong tangent dimension");
        ld scale = maxAbs(v);
        if (!std::isfinite(scale)) throw SpaceError("spherical: non-finite tangent");
        if (scale == 0) return 0;
        Sum prod, sq;
        for (int32_t i = 0; i < _dim; i++) {
                ld q = v[i] / scale;
                prod.addProduct(a[i], q);
                sq.add(q * q);
        }
        if (std::abs(prod.result()) > tolerance() * std::sqrt(dot(a, a) * sq.result()))
                throw SpaceError("spherical: vector is not tangent");
        return scale;
}

ld SphericalSpace::tangentNorm(const Pt& at, const Pt& v) const {
        if (!isValid(at)) throw SpaceError("tangentNorm: invalid point");
        ld scale = checkTangent(at, v);
        ld res = scale * scaledNorm(v, scale);
        if (!std::isfinite(res)) throw SpaceError("tangentNorm: overflow");
        return res;
}

ld SphericalSpace::tangentProd(const Pt& at, const Pt& u, const Pt& v) const {
        if (!isValid(at)) throw SpaceError("tangentProd: invalid point");
        checkTangent(at, u);
        checkTangent(at, v);
        return dot(u, v, true);
}

ld SphericalSpace::dist(const Pt& a, const Pt& b) const {
        ld na = pointNorm(a), nb = pointNorm(b);
        if (!na || !nb) throw SpaceError("spherical dist: invalid point");
        return arc(a, b, na, nb, false).angle();
}

Pt SphericalSpace::logMap(const Pt& from, const Pt& to) const {
        ld na = pointNorm(from), nb = pointNorm(to);
        if (!na || !nb) throw SpaceError("spherical logMap: invalid point");
        Arc path = arc(from, to, na, nb, true);
        if (path.direction.empty()) {
                if (path.cosine < 0) throw SpaceError("logMap: antipodal points");
                return Pt(_dim, 0);
        }
        ld theta = path.angle();
        Pt& u = path.direction;
        if (theta < small) {
                Sum sq;
                for (ld& x : u) {
                        ld y = theta * x, error = y / theta - x;
                        sq.add(error * error);
                        x = y;
                }
                if (!checkTangent(from, u) || std::sqrt(sq.result()) > tolerance())
                        throw SpaceError("logMap: direction underflow");
        } else {
                for (ld& x : u) x *= theta;
        }
        return std::move(path.direction);
}

Pt SphericalSpace::expMap(const Pt& from, const Pt& tangent) const {
        ld na = pointNorm(from);
        if (!na) throw SpaceError("spherical expMap: invalid point");
        ld scale = checkTangent(from, tangent);
        if (scale == 0) return from;
        int j = tangentScale(scale);
        Pt res = scaledProjection(from, tangent, j);
        ld len = length(res), t = std::scalbn(len, j);
        if (!std::isfinite(t) || t == 0) throw SpaceError("expMap: step out of range");
        if (t <= std::sqrt(Limits::epsilon())) {
                ld c = 1 - t * t / 2, sinc = 1 - t * t / 6;
                for (int32_t i = 0; i < _dim; i++)
                        res[i] = std::fma(std::scalbn(res[i], j), sinc, c * (from[i] / na));
        } else {
                ld c = std::cos(t), s = std::sin(t);
                for (int32_t i = 0; i < _dim; i++)
                        res[i] = std::fma(res[i] / len, s, c * (from[i] / na));
        }
        normalize(res);
        return res;
}

Pt SphericalSpace::transport(const Pt& from, const Pt& to, const Pt& tangent) const {
        ld na = pointNorm(from), nb = pointNorm(to);
        if (!na || !nb) throw SpaceError("spherical transport: invalid point");
        ld scale = checkTangent(from, tangent);
        Arc path = arc(from, to, na, nb, true);
        if (path.direction.empty()) {
                if (path.cosine < 0) throw SpaceError("transport: antipodal points");
                return tangent;
        }
        if (scale == 0) return tangent;
        int j = tangentScale(scale);
        Pt res = scaledProjection(from, tangent, j);
        ld alpha = dot(res, path.direction);
        ld h = std::hypot(path.sine, path.cosine);
        ld s = path.sine / h, c = path.cosine / h;
        // c - 1 без потери точности при малых углах.
        ld delta = c >= 0 ? -s * s / (1 + c) : c - 1;
        for (int32_t i = 0; i < _dim; i++)
                res[i] = std::fma(alpha, delta * path.direction[i] - s * (from[i] / na), res[i]);
        project(to, res);
        ld len = j < 0 ? length(res) : 0;
        Sum sq;
        for (ld& x : res) {
                ld y = j == 0 ? x : std::scalbn(x, j);
                if (!std::isfinite(y)) throw SpaceError("transport: overflow");
                if (j < 0) {
                        ld error = std::scalbn(y, -j) - x;
                        sq.add(error * error);
                }
                x = y;
        }
        if (j < 0 && (!checkTangent(to, res) || std::sqrt(sq.result()) > tolerance() * len))
                throw SpaceError("transport: direction underflow");
        return res;
}

Pt SphericalSpace::normalizePoint(const Pt& p, const std::vector<int32_t>& figSize) const {
        if (p.size() != size_t(_dim) || figSize.size() != size_t(_dim))
                throw SpaceError("spherical normalizePoint: wrong dimension");
        Pt res = p;
        normalize(res);
        return res;
}

ld SphericalSpace::volume(const std::vector<int32_t>& figSize) const {
        if (figSize.size() != size_t(_dim)) throw SpaceError("spherical volume: wrong dimension");
        ld h = _dim / 2.0L;
        ld res = std::exp(std::log(2.0L) + h * std::log(pi) - std::lgamma(h));
        if (!std::isfinite(res) || res == 0) throw SpaceError("spherical volume: out of range");
        return res;
}

Pt SphericalSpace::randomPoint(std::mt19937& rng) const {
        std::normal_distribution<ld> dist;
        Pt res(_dim);
        do {
                for (ld& x : res) x = dist(rng);
        } while (maxAbs(res) == 0);
        normalize(res);
        return res;
}

namespace {

int sign(ld x) { return (x > 0) - (x < 0); }

int minorSign(const Pt& a, const Pt& b, int i, int j) {
        return sign(minor2(a[i], a[j], b[i], b[j]).value);
}

// 1 для общего луча, -1 для противоположных, 0 для разных прямых.
int parallel(const Pt& a, const Pt& b) {
        int k = 0;
        for (int i = 1; i < 3; i++)
                if (std::abs(a[i]) > std::abs(a[k])) k = i;
        for (int i = 0; i < 3; i++)
                if (minorSign(a, b, k, i) != 0) return 0;
        return sign(a[k]) * sign(b[k]);
}

struct Interval {
        ld lo, hi;
};

Interval outward(ld lo, ld hi) {
        return {std::nextafter(lo, -Limits::infinity()), std::nextafter(hi, Limits::infinity())};
}

Interval product(ld a, ld b) {
        if (a == 0 || b == 0) return {0, 0};
        ld p = a * b;
        return outward(p, p);
}

constexpr int unknown = 2;

int integerSign(const Pt& a, const Pt& b, const Pt& c) {
#ifdef __SIZEOF_INT128__
        // Шесть произведений по три 41-битных числа укладываются в 126 бит.
        __int128_t z[3][3];
        int i = 0;
        for (auto row : {&a, &b, &c}) {
                int shift = 41 - exponent(maxAbs(*row));
                for (int j = 0; j < 3; j++) {
                        ld x = (*row)[j], v = std::scalbn(x, shift);
                        if (std::trunc(v) != v || std::abs(v) >= 0x1p41L || std::scalbn(v, -shift) != x)
                                return unknown;
                        z[i][j] = static_cast<__int128_t>(v);
                }
                i++;
        }
        __int128_t det = 0;
        for (int k = 0; k < 3; k++) {
                int u = (k + 1) % 3, v = (k + 2) % 3;
                det += z[0][k] * (z[1][u] * z[2][v] - z[1][v] * z[2][u]);
        }
        return (det > 0) - (det < 0);
#else
        (void)a; (void)b; (void)c;
        return unknown;
#endif
}

int determinantSign(const Pt& a, const Pt& b, const Pt& c) {
        const Pt* rows[] = {&a, &b, &c};
        for (int k = 0; k < 3; k++) {
                const Pt& x = *rows[k];
                const Pt& y = *rows[(k + 1) % 3];
                const Pt& z = *rows[(k + 2) % 3];
                bool positive = false, negative = false;
                for (int i = 0; i < 3; i++) {
                        int s = sign(x[i]) * minorSign(y, z, (i + 1) % 3, (i + 2) % 3);
                        positive |= s > 0;
                        negative |= s < 0;
                }
                if (!positive || !negative) return int(positive) - int(negative);

                Interval sum{0, 0};
                for (int i = 0; i < 3; i++) {
                        if (x[i] == 0) continue;
                        int u = (i + 1) % 3, v = (i + 2) % 3;
                        Interval p = product(y[u], z[v]), q = product(y[v], z[u]);
                        Interval diff = outward(p.lo - q.hi, p.hi - q.lo);
                        ld l = x[i] * diff.lo, h = x[i] * diff.hi;
                        Interval term = outward(std::min(l, h), std::max(l, h));
                        sum = outward(sum.lo + term.lo, sum.hi + term.hi);
                }
                if (sum.lo > 0) return 1;
                if (sum.hi < 0) return -1;
        }
        return integerSign(a, b, c);
}

enum class Position { Outside, Inside, OffPlane };

// При гипотезе X = αA + βB знаки коэффициентов должны совпасть во всех проекциях.
Position inPlane(const Pt& a, const Pt& b, const Pt& x) {
        int alpha = unknown, beta = unknown;
        for (int i = 0; i < 3; i++) {
                int j = (i + 1) % 3;
                int d = minorSign(a, b, i, j);
                int u = minorSign(x, b, i, j), v = minorSign(a, x, i, j);
                if (!d) {
                        if (u || v) return Position::OffPlane;
                        continue;
                }
                if (alpha != unknown && (alpha != u * d || beta != v * d)) return Position::OffPlane;
                alpha = u * d;
                beta = v * d;
        }
        return alpha >= 0 && beta >= 0 ? Position::Inside : Position::Outside;
}

bool onArc(const Pt& a, const Pt& b, const Pt& x) {
        if (inPlane(a, b, x) != Position::Inside) return false;
        int s = determinantSign(a, b, x);
        if (s == unknown) throw SpaceError("spherical crossing: unresolved orientation");
        return s == 0;
}

} // namespace

bool SphericalSpace::areGeodesicSegmentsCrossing(const Pt& a, const Pt& b, const Pt& c, const Pt& d) const {
        if (_dim != 3) throw SpaceError("spherical crossing: expected S^2");
        if (!isValid(a) || !isValid(b) || !isValid(c) || !isValid(d))
                throw SpaceError("spherical crossing: invalid point");
        int ab = parallel(a, b), cd = parallel(c, d);
        if (ab < 0 || cd < 0) throw SpaceError("spherical crossing: antipodal endpoints");
        if (parallel(a, c) == 1 || parallel(a, d) == 1 || parallel(b, c) == 1 || parallel(b, d) == 1)
                return false;
        if (ab && cd) return false;
        if (ab) return onArc(c, d, a);
        if (cd) return onArc(a, b, c);

        std::array<int, 4> signs = {determinantSign(a, b, c), determinantSign(a, b, d),
                                    determinantSign(c, d, a), determinantSign(c, d, b)};
        for (int i : {0, 2})
                if (signs[i] != unknown && signs[i] != 0 && signs[i] == signs[i + 1]) return false;

        const Pt* pts[] = {&c, &d, &a, &b};
        std::array<Position, 4> pos{};
        int variants = 1;
        for (int i = 0; i < 4; i++) {
                if (signs[i] != 0 && signs[i] != unknown) continue;
                pos[i] = i < 2 ? inPlane(a, b, *pts[i]) : inPlane(c, d, *pts[i]);
                if (signs[i] == 0 && pos[i] == Position::Inside) return true;
                if (signs[i] == unknown) variants *= 3;
        }

        // Неопределённый знак важен только при разных ответах в совместимых случаях.
        int answer = unknown;
        for (int mask = 0; mask < variants; mask++) {
                auto s = signs;
                int code = mask;
                for (int& value : s) {
                        if (value == unknown) {
                                value = code % 3 - 1;
                                code /= 3;
                        }
                }
                if ((!s[0] && !s[1]) != (!s[2] && !s[3])) continue;
                bool possible = true, hit = false, planar = false;
                for (int i = 0; i < 4; i++) {
                        if (s[i] != 0) continue;
                        planar = true;
                        if (pos[i] == Position::OffPlane) possible = false;
                        if (pos[i] == Position::Inside) {
                                int j = i < 2 ? 2 : 0;
                                if (s[j] != -s[j + 1]) possible = false;
                                hit = true;
                        }
                }
                if (!possible) continue;
                // (A×B)×(C×D) = Q C − P D = R B − T A: обе дуги проходят через один луч.
                if (!planar) hit = s[1] == s[2] && s[1] == -s[0] && s[1] == -s[3];
                if (answer != unknown && answer != int(hit))
                        throw SpaceError("spherical crossing: unresolved orientation");
                answer = hit;
        }
        if (answer == unknown) throw SpaceError("spherical crossing: inconsistent signs");
        return answer;
}

} // namespace gd
