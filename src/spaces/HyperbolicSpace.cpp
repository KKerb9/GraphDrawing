#include "HyperbolicSpace.h"

#include <cmath>
#include <algorithm>

namespace gd {

HyperbolicSpace::HyperbolicSpace(int32_t dim) : _dim(dim), _name("hyperbolic") {}

std::string HyperbolicSpace::name() const {
        return _name;
}

int32_t HyperbolicSpace::dimension() const noexcept {
        return _dim;
}

ld HyperbolicSpace::lorentzProd(const Pt& a, const Pt& b) const {
        if (static_cast<int32_t>(a.size()) != _dim + 1 || static_cast<int32_t>(b.size()) != _dim + 1) {
                throw SpaceError("lorentzProd: size != dim + 1");
        }
        ld res = -a[0] * b[0];
        for (int32_t i = 1; i <= _dim; i++) {
                res += a[i] * b[i];
        }
        return res;
}

Pt HyperbolicSpace::lift(const Pt& x) const {
        if (!isValid(x)) throw SpaceError("lift: size != dim");
        ld sqNorm = 0.0L;
        for (int32_t i = 0; i < _dim; i++) {
                sqNorm += x[i] * x[i];
        }

        Pt res(_dim + 1, 0.0L);
        res[0] = std::sqrtl(1.0L + sqNorm);
        for (int32_t i = 0; i < _dim; i++) {
                res[i + 1] = x[i];
        }
        return res;
}

Pt HyperbolicSpace::toKlein(const Pt& x) const {
        if (!isValid(x)) throw SpaceError("toKlein: size != dim");
        ld sqNorm = 0.0L;
        for (int32_t i = 0; i < _dim; i++) {
                sqNorm += x[i] * x[i];
        }
        return x / std::sqrtl(1.0L + sqNorm);
}

Pt HyperbolicSpace::defaultToTangent(const Pt& def) const {
        if (static_cast<int32_t>(def.size()) != _dim + 1) {
                throw SpaceError("defaultToTangent: size != dim + 1");
        }
        Pt res(_dim, 0.0L);
        for (int32_t i = 0; i < _dim; i++) {
                res[i] = def[i + 1];
        }
        return res;
}

Pt HyperbolicSpace::tangentToDefault(const Pt& at, const Pt& tangent) const {
        if (!isValid(at) || !isValid(tangent)) throw SpaceError("tangentToDefault: size != dim");
        ld x0 = std::sqrtl(1.0L + norm(at) * norm(at));
        ld dot = 0.0L;
        for (int32_t i = 0; i < _dim; i++) {
                dot += at[i] * tangent[i];
        }

        Pt res(_dim + 1, 0.0L);
        res[0] = dot / x0;
        for (int32_t i = 0; i < _dim; i++) {
                res[i + 1] = tangent[i];
        }
        return res;
}

ld HyperbolicSpace::boxClearance(const Pt& point, const std::vector<int32_t>& sides) const {
	ld clearance = std::numeric_limits<ld>::infinity();
	for (size_t j = 0; j < sides.size(); ++j)
		clearance = std::min(clearance, std::asinh(sides[j] / 2.0L) - std::asinh(std::abs(point[j])));
	return clearance;
}

Pt HyperbolicSpace::cubicDistanceHessian(const Pt& at, const Pt& target, const Pt& direction) const {
	const Pt radial = logMap(at, target);
	const ld d = tangentNorm(at, radial);
	if (d == 0) return Pt(direction.size(), 0);
	const ld transverse = d * d / std::tanh(d);
	return direction * transverse + radial * ((2 * d - transverse) * tangentProd(at, radial, direction) / (d * d));
}

ld HyperbolicSpace::dist(const Pt& a, const Pt& b) const {
        if (!isValid(a) || !isValid(b)) throw SpaceError("dist: size != dim");
        ld aa = 0, bb = 0, ab = 0;
        for (int j = 0; j < _dim; ++j) {
                aa += a[j] * a[j];
                bb += b[j] * b[j];
                ab += a[j] * b[j];
        }
        const ld product = std::sqrt(1 + aa) * std::sqrt(1 + bb);
        const ld coshD = product - ab;
        if (coshD - 1 > 1e-6L * product) return std::acosh(coshD);
        const ld ra = std::sqrt(aa), rb = std::sqrt(bb);
        if (ra == 0 || rb == 0) return std::asinh(std::max(ra, rb));
        // Hyperbolic law of cosines in half-angle form. This also resolves
        // nearby points at large radius where A0*B0 - dot(a,b) loses digits.
        ld angularSq = 0;
        for (int j = 0; j < _dim; ++j) {
                const ld delta = a[j] / ra - b[j] / rb;
                angularSq += delta * delta;
        }
        const ld radial = std::sinh((std::asinh(ra) - std::asinh(rb)) / 2);
        return 2 * std::asinh(std::hypot(radial, std::sqrt(ra) * std::sqrt(rb) * std::sqrt(angularSq) / 2));
}

ld HyperbolicSpace::norm(const Pt& vec) const {
        if (!isValid(vec)) throw SpaceError("norm: size != dim");
        ld summ = 0.0L;
        for (int32_t i = 0; i < _dim; i++) {
                summ += vec[i] * vec[i];
        }
        return std::sqrtl(summ);
}

Pt HyperbolicSpace::logMap(const Pt& from, const Pt& to) const {
        if (!isValid(from) || !isValid(to)) throw SpaceError("logMap: size != dim");
        const ld d = dist(from, to);
        if (d == 0) return Pt(_dim, 0.0L);
        const ld halfSinh = std::sinh(d / 2);
        const ld coshMinusOne = 2 * halfSinh * halfSinh;
        return ((to - from) - from * coshMinusOne) * (d / std::sinh(d));
}

Pt HyperbolicSpace::expMap(const Pt& from, const Pt& tangent) const {
        if (from.size() != size_t(_dim) || tangent.size() != size_t(_dim))
                throw SpaceError("expMap: dimension mismatch");
        if (!isValid(from)) throw SpaceError("expMap: nonfinite base point");
        if (!isValid(tangent)) throw SpaceError("expMap: nonfinite tangent");
        const ld vNorm = tangentNorm(from, tangent);
        if (vNorm == 0) {
                return from;
        }

        const ld r = norm(from);
        ld dot = 0;
        for (int j = 0; j < _dim; ++j) dot += from[j] * tangent[j];
        const ld sh = std::sinh(vNorm);
        if (dot < 0 && r > 1) {
                // Inward motion: r*cosh(t) and the radial part of v*sinh(t)
                // nearly cancel. Use rapidity subtraction plus the transverse correction.
                const ld time = std::hypot(1.0L, r);
                const ld cosAngle = (dot / r / time) / vNorm;
                Pt transverse(_dim, 0);
                for (int i = 0; i < _dim; ++i)
                        for (int j = 0; j < i; ++j) {
                                const ld area = ((from[j] * tangent[i] - from[i] * tangent[j]) / r) / vNorm;
                                transverse[i] += (from[j] / r) * area;
                                transverse[j] -= (from[i] / r) * area;
                        }
                ld sinSq = 0;
                for (ld v : transverse) sinSq += v * v;
                const ld radial = std::sinh(std::asinh(r) - vNorm) + time * sh * (sinSq / (1 - cosAngle));
                return (from / r) * radial + transverse * sh;
        }
        return from * std::cosh(vNorm) + tangent * (sh / vNorm);
}

Pt HyperbolicSpace::transport(const Pt& from, const Pt& to, const Pt& tangent) const {
	if (from == to) return tangent;
	// For well-separated directions use the ambient Lorentz formula directly.
	// Forming log_X(Y) there can lose its small transverse component in the
	// spatial chart, even when both the input and transported vector fit.
	const ld xTime = std::hypot(1.0L, norm(from)), yTime = std::hypot(1.0L, norm(to));
	ld xy = 0, xv = 0, yv = 0;
	for (int j = 0; j < _dim; ++j) {
		xy += from[j] * to[j];
		xv += from[j] * tangent[j];
		yv += to[j] * tangent[j];
	}
	const ld product = xTime * yTime;
	const ld denominator = 1 + (product - xy);
	if (denominator > 1e-4L * product && std::abs(xy) < 0.9L * product) {
		const ld factor = (yv - (xv / xTime) * yTime) / denominator;
		return tangent + (from + to) * factor;
	}
	const ld d = dist(from, to);
	if (d == 0) return tangent;
	// <Y,V>_L / (1+cosh(d)) = tanh(d/2) * <log_X(Y)/d,V>_X.
	const ld factor = std::tanh(d / 2) * tangentProd(from, logMap(from, to) / d, tangent);
	return tangent + (from + to) * factor;
}

std::vector<Pt> HyperbolicSpace::orthonormalFrame(const Pt& at) const {
	// In spatial coordinates the radial metric eigenvalue is 1/(1+|x|²);
	// all Euclidean directions perpendicular to x already have intrinsic norm one.
	const ld r = norm(at);
	std::vector<Pt> basis(_dim, Pt(_dim));
	if (r == 0) {
		for (int j = 0; j < _dim; ++j) basis[j][j] = 1;
		return basis;
	}
	// A Householder reflector gives the transverse basis without subtracting
	// nearly parallel radial vectors. Choosing the sign avoids a small pivot.
	Pt reflector = at / r;
	const ld sign = std::copysign(1.0L, reflector[0]);
	reflector[0] += sign;
	const ld denominator = sign * reflector[0];
	basis[0] = at * (std::hypot(1.0L, r) / r);
	for (int j = 1; j < _dim; ++j) {
		basis[j] = reflector * (-reflector[j] / denominator);
		basis[j][j] += 1;
	}
	return basis;
}

ld HyperbolicSpace::tangentProd(const Pt& at, const Pt& u, const Pt& v) const {
	// Lagrange's identity rewrites the Lorentz subtraction as an ordinary
	// dot product of scaled components and exterior products. For u=v every
	// term is nonnegative, including for a purely radial vector far from zero.
	const ld time = std::hypot(1.0L, norm(at));
	ld result = 0;
	for (int i = 0; i < _dim; ++i) {
		result += (u[i] / time) * (v[i] / time);
		for (int j = i + 1; j < _dim; ++j) {
			const ld a = (at[i] * u[j] - at[j] * u[i]) / time;
			const ld b = (at[i] * v[j] - at[j] * v[i]) / time;
			result += a * b;
		}
	}
	return result;
}

ld HyperbolicSpace::tangentNorm(const Pt& at, const Pt& tangent) const {
	return std::sqrt(tangentProd(at, tangent, tangent));
}

Pt HyperbolicSpace::normalizePoint(const Pt& p, const std::vector<int32_t>& figSize) const {
        if (!isValid(p)) throw SpaceError("normalizePoint: size != dim");
        if (static_cast<int32_t>(figSize.size()) != _dim) {
                throw SpaceError("normalizePoint: figSize size != dim");
        }
        Pt res = p;
        for (int32_t i = 0; i < _dim; i++) {
                ld bound = (ld)figSize[i] / 2.0L;
                res[i] = std::min(bound, std::max(-bound, res[i]));
        }
        return res;
}

ld HyperbolicSpace::volume(const std::vector<int32_t>& figSize) const {
        if (static_cast<int32_t>(figSize.size()) != _dim) {
                throw SpaceError("volume: figSize size != dim");
        }

        ld res = 1.0L;
        for (int32_t i = 0; i < _dim; i++) {
                res *= std::fabsl((ld)figSize[i]);
        }
        return res;
}

bool HyperbolicSpace::areGeodesicSegmentsCrossing(
                const Pt& a,
                const Pt& b,
                const Pt& c,
                const Pt& d
) const {
        if (_dim != 2) {
                throw SpaceError("areGeodesicSegmentsCrossing: hyperbolic dimension != 2");
        }
        if (!isValid(a) || !isValid(b) || !isValid(c) || !isValid(d)) {
                throw SpaceError("areGeodesicSegmentsCrossing: size != dim");
        }
        auto toKlein = [&](const Pt& p) -> Pt {
                ld x0 = std::sqrtl(1.0L + p[0] * p[0] + p[1] * p[1]);
                return p / x0;
        };
        return areEuclideanSegmentsCrossing2D(
                toKlein(a), toKlein(b), toKlein(c), toKlein(d)
        );
}

bool HyperbolicSpace::isValid(const Pt& c) const {
        if (static_cast<int32_t>(c.size()) != _dim) return false;
        for (int32_t i = 0; i < _dim; i++) {
                if (!std::isfinite(c[i])) return false;
        }
        return true;
}

} // namespace gd
