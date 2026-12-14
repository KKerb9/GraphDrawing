#include "spaces/EuclideanSpace.h"
#include "spaces/HyperbolicSpace.h"
#include "spaces/KleinSpace.h"
#include "spaces/PoincareSpace.h"

#include "layouts/FaRProblem.h"
#include "io/Config.h"
#include <cmath>
#include <stdexcept>

namespace {
using namespace gd;

void expectClose(ld a, ld b) {
	if (!(std::abs(a - b) <= 1e-11L * (1 + std::abs(b)))) {
		throw std::runtime_error("parallel transport: unexpected component or norm");
	}
}

void expectVector(const Pt& actual, const Pt& expected) {
	if (actual.size() != expected.size()) throw std::runtime_error("wrong dimension");
	for (size_t i = 0; i < actual.size(); ++i) expectClose(actual[i], expected[i]);
}

void checkGeodesic(const Space& space, const Pt& x, const Pt& y, const Pt& v) {
	const Pt transported = space.transport(x, y, v);
	expectClose(space.tangentNorm(y, transported), space.tangentNorm(x, v));
	expectVector(space.transport(y, x, transported), v);
	expectVector(space.transport(x, x, v), v);
	expectVector(space.transport(x, y, Pt(v.size(), 0)), Pt(v.size(), 0));
	// The velocity of the geodesic at y points away from x.
	expectVector(space.transport(x, y, space.logMap(x, y)), space.logMap(y, x) * -1.0L);
	const Pt u = space.logMap(x, y);
	const ld a = space.tangentNorm(x, u), b = space.tangentNorm(x, v);
	const ld c = space.tangentNorm(x, u + v);
	expectClose(space.tangentProd(x, u, v), (c*c - a*a - b*b) / 2);
	expectClose(space.tangentProd(x, v, v), b*b);
}

void checkCubicHessian(const Space& space) {
	Pt x(space.dimension()), y(x), v(x);
	for (int i = 0; i < space.dimension(); ++i) {
		x[i] = 0.1L * (i + 1);
		y[i] = 0.2L - 0.1L * i;
		v[i] = 0.3L + 0.05L * i;
	}
	const Pt analytic = space.cubicDistanceHessian(x, y, v);
	const Pt numerical = space.Space::cubicDistanceHessian(x, y, v);
	if (space.tangentNorm(x, analytic - numerical) > 1e-8L)
		throw std::runtime_error("cubic distance Hessian disagrees with covariant finite difference");
}

void checkDistantFrame(int dim) {
	const HyperbolicSpace space(dim);
	Pt x(dim);
	x[0] = 3e12L;
	x[1] = -4e12L;
	const auto basis = space.orthonormalFrame(x);
	for (int i = 0; i < dim; ++i) {
		for (int j = 0; j < dim; ++j)
			expectClose(space.tangentProd(x, basis[i], basis[j]), i == j ? 1 : 0);
		const Pt y = space.expMap(x, basis[i] * 0.5L);
		// Spatial coordinates are O(1e12); allow their rounding error.
		if (std::abs(space.dist(x, y) - 0.5L) > 2e-6L)
			throw std::runtime_error("invalid geodesic step at large radius");
	}
}

void checkSeparatedDirections(int dim) {
	const HyperbolicSpace space(dim);
	for (ld radius : {1e-3L, 1.0L, 100.0L, 10000.0L, 1e8L, 1e12L}) {
		Pt x(dim), y(dim), perpendicular(dim);
		x[0] = 0.6L * radius;
		x[1] = 0.8L * radius;
		y[0] = -x[1];
		y[1] = x[0];
		perpendicular[0] = -0.8L;
		perpendicular[1] = 0.6L;
		// Spatial directions are perpendicular: cosh(d) = 1 + radius².
		const ld expected = 2 * std::asinh(radius / std::sqrt(2.0L));
		expectClose(space.dist(x, y), expected);
		const Pt carried = space.transport(x, y, perpendicular);
		expectClose(space.tangentNorm(y, carried), 1);
		if (radius <= 10000) {
			const auto back = space.expMap(x, space.logMap(x, y));
			if (!(space.dist(back, y) < 1e-6L))
				throw std::runtime_error("exp/log round trip on an oblique geodesic");
		}
	}
}

void checkCloseRepulsion(const Space& space) {
	Graph graph(2);
	DefaultBorderPolicy border({}, 1);
	FaRProblem problem{graph, space, border, 1};
	const std::vector<Pt> coords{{0, 0}, {1e-16L, 0}};
	const ld d = space.dist(coords[0], coords[1]);
	const auto forces = problem.computeForces(coords);
	expectClose(space.tangentNorm(coords[0], forces[0]) * d, 1);
	expectClose(space.dist(coords[0], space.expMap(coords[0], coords[1])) / d, 1);
}

void checkEnergyDerivative(const Space& space) {
	Graph graph(3);
	graph.addEdge(0, 1);
	graph.addEdge(0, 1);
	graph.addEdge(1, 2);
	graph.addEdge(0, 0);
	DefaultBorderPolicy border({}, 1);
	FaRProblem problem{graph, space, border, 1.3L};
	std::vector<Pt> x{{0.4L, 0.1L}, {-0.3L, 0.5L}, {0, 0.7L}};
	Pt v{0.3L, -0.8L};
	const auto f = problem.computeForces(x);
	const auto deriv = -space.tangentProd(x[0], f[0], v);
	const auto start = x[0];
	const ld h = 2e-6L;
	x[0] = space.expMap(start, v * h);
	const ld plus = problem.energy(x);
	x[0] = space.expMap(start, v * -h);
	const ld minus = problem.energy(x);
	if (std::abs(deriv - (plus - minus) / (2*h)) > 1e-8L)
		throw std::runtime_error("energy derivative disagrees with FaR forces");
}

}

int main() {
	using namespace gd;
	for (int dim : {2, 3, 4}) {
		checkCubicHessian(EuclideanSpace(dim));
		checkCubicHessian(HyperbolicSpace(dim));
		checkDistantFrame(dim);
		checkSeparatedDirections(dim);
	}
	const HyperbolicSpace plane(2);
	const Pt distant{1e12L, 0}, farther{2e12L, 0}, close{1, 0};
	const Pt radial = plane.orthonormalFrame(distant)[0];
	expectClose(plane.tangentNorm(farther, plane.transport(distant, farther, radial)), 1);
	expectVector(plane.expMap(distant, plane.logMap(distant, close)), close);
	checkCloseRepulsion(EuclideanSpace(2));
	checkCloseRepulsion(HyperbolicSpace(2));
	checkEnergyDerivative(EuclideanSpace(2));
	checkEnergyDerivative(HyperbolicSpace(2));
	const EuclideanSpace euclidean(3);
	const HyperbolicSpace hyperbolic(3);
	const Pt x{0.3L, -0.5L, 0.7L}, y{-1, 0.5L, 1}, v{1, 3, -2};
	checkGeodesic(euclidean, x, y, v);
	expectVector(euclidean.transport(x, y, v), v);
	checkGeodesic(hyperbolic, x, y, v);
	expectClose(hyperbolic.tangentProd(x, v, y), hyperbolic.lorentzProd(
		hyperbolic.tangentToDefault(x, v), hyperbolic.tangentToDefault(x, y)
	));
	expectVector(hyperbolic.transport({0, 0, 0}, {3, 0, 0}, v), {std::sqrt(10.0L), 3, -2});

	const KleinSpace klein(2, 5);
	const PoincareSpace poincare(2, 5);
	const Pt a{1, 2}, b{-2, 0.5L}, w{10, -3};
	checkGeodesic(klein, a, b, w);
	expectVector(klein.transport(a, b, w), w);
	checkGeodesic(poincare, a, b, w);
	expectVector(poincare.transport({0, 0}, {3, 0}, w), w * 0.64L);

	const PoincareSpace disk(2, 1);
	const ld near = 1 - std::ldexp(1.0L, -38), far = 1 - std::ldexp(1.0L, -37);
	const Pt from{near, 0}, to{far, 0};
	const ld radialDistance = 2 * (std::atanh(near) - std::atanh(far));
	expectClose(disk.dist(from, from), 0);
	expectClose(disk.dist(from, to), radialDistance);
	expectClose(disk.tangentNorm(from, disk.logMap(from, to)), radialDistance);
}
