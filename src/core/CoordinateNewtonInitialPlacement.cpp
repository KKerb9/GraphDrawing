// Adapted from Hiroki Hamaguchi's solve_init.cpp and grid.hpp (see CN-LICENSE).
#include "InitialPlacement.h"

#include <limits>
#include <random>
#include <numeric>
#include "MetricBallSites.h"
#include "../layouts/FaRProblem.h"
#include <unordered_map>

namespace gd {
namespace {

// Axial indices of a ball center. Adjacent centers are one diameter apart.
struct Site {
	int q, r;
};

constexpr double rowHeight = 0.86602540378443864676;

std::pair<double, double> center(Site site) {
	return {site.q + 0.5 * site.r, site.r * rowHeight};
}

Site nearestCenter(double x, double y) {
	const double r = y / rowHeight, q = x - r / 2, s = -q - r;
	int qi = std::lround(q), ri = std::lround(r), si = std::lround(s);
	const double eq = std::abs(qi - q), er = std::abs(ri - r), es = std::abs(si - s);
	if (eq > er && eq > es) qi = -ri - si;
	else if (er > es) ri = -qi - si;
	return {qi, ri};
}

class BallGrid {
public:
	BallGrid(int n, uint32_t seed, const std::vector<int32_t>& sides, bool finiteGrid) {
		if (sides.empty()) {
			int radius = 0;
			while (3LL * radius * (radius + 1) + 1 < 2LL * n) ++radius;
			const int width = 2 * radius + 1;
			if (finiteGrid) axialWidth = width;
			for (int r = 0; r < width; ++r)
				for (int q = std::max(0, radius - r); q <= std::min(width - 1, 3 * radius - r); ++q)
					sites.push_back({q, r});
		} else {
			// A staggered rectangular patch with at least two starting sites per vertex.
			const int64_t count = 2LL * n;
			const int64_t cols = std::clamp<int64_t>(
				std::llround(std::sqrt(count * rowHeight * sides[0] / sides[1])), 1, count);
			const int64_t rows = (count + cols - 1) / cols;
			const double spanX = cols - 1 + (rows > 1 ? 0.5 : 0.0);
			const double spanY = (rows - 1) * rowHeight;
			const double diameter = std::min(sides[0] / (spanX + 1), sides[1] / (spanY + 1));
			// Bounds in lattice units, inset by one ball radius.
			halfWidth = (sides[0] / diameter - 1) / 2;
			halfHeight = (sides[1] / diameter - 1) / 2;
			if (finiteGrid) {
				halfWidth = std::min(halfWidth, spanX / 2);
				halfHeight = std::min(halfHeight, spanY / 2);
			}
			midX = spanX / 2;
			midY = spanY / 2;
			for (int64_t r = 0; r < rows; ++r)
				for (int64_t col = 0; col < cols; ++col)
					sites.push_back({static_cast<int>(col - r / 2), static_cast<int>(r)});
		}
		std::mt19937 rng(seed);
		std::shuffle(sites.begin(), sites.end(), rng);
		sites.resize(n);
		occupants.reserve(n);
		for (int i = 0; i < n; ++i) occupants.emplace(key(sites[i]), i);
	}

	Site site(int v) const { return sites[v]; }

	Pt point(int v) const {
		const auto [x, y] = center(site(v));
		return {x, y};
	}
	void moveTo(int v, const Pt& p) { move(v, nearestCenter(p[0], p[1])); }

	void move(int v, Site target) {
		if (axialWidth && (target.q < 0 || target.r < 0 || target.q >= axialWidth || target.r >= axialWidth)) return;
		const auto [x, y] = center(target);
		if (std::abs(x - midX) > halfWidth || std::abs(y - midY) > halfHeight) return;
		const Site old = sites[v];
		const auto found = occupants.find(key(target));
		if (found == occupants.end()) {
			occupants.erase(key(old));
			occupants.emplace(key(target), v);
		} else {
			sites[found->second] = old;
			std::swap(found->second, occupants.at(key(old)));
		}
		sites[v] = target;
	}
private:
	static uint64_t key(Site site) {
		return (uint64_t(uint32_t(site.q)) << 32) | uint32_t(site.r);
	}
	int axialWidth = 0;
	double midX = 0, midY = 0;
	double halfWidth = std::numeric_limits<double>::infinity();
	double halfHeight = std::numeric_limits<double>::infinity();
	std::vector<Site> sites;
	std::unordered_map<uint64_t, int> occupants;
};

using Frame = std::vector<Pt>;

// Generate distinct sites in all intrinsic dimensions, growing out from the origin.
// The same metric index rounds proposals and introduces a center when a ball fits.
class GeodesicGrid {
	const Space& space;
	const std::vector<int32_t>& sides;
	MetricBallSites centers;
	bool finite;
	ld packingRadius = 0;
	std::vector<size_t> vertices;
	std::vector<int> owners;
	bool fits(const Pt& p) const {
		return std::all_of(p.begin(), p.end(), [](ld x) { return std::isfinite(x); })
			&& space.isValid(p) && (sides.empty() || space.boxClearance(p, sides) >= diameter / 2);
	}
public:
	ld diameter;
	GeodesicGrid(const Space& s, const std::vector<int32_t>& box, int n, uint32_t seed, ld spacing, bool finiteGrid)
		: space(s), sides(box), centers(s), finite(finiteGrid), diameter(spacing) {
		const Pt origin(s.dimension(), 0);
		centers.snap(origin, diameter);
		const size_t target = 2ULL * n;
		for (size_t i = 0; centers.size() < target; ++i) {
			if (i == centers.size()) throw InitialPlacementError("cn: insufficient ball centers in placement domain");
			const Pt p = centers[i];
			for (const Pt& axis : s.orthonormalFrame(p)) {
				for (int sign : {-1, 1}) {
					const Pt candidate = s.expMap(p, axis * (sign * diameter));
					if (fits(candidate)) centers.snap(candidate, diameter);
				}
			}
		}
		if (finite)
			for (size_t j = 0; j < centers.size(); ++j)
				packingRadius = std::max(packingRadius, s.dist(origin, centers[j]));
		vertices.resize(centers.size());
		std::iota(vertices.begin(), vertices.end(), size_t(0));
		std::mt19937 rng(seed);
		std::shuffle(vertices.begin(), vertices.end(), rng);
		vertices.resize(n);
		owners.assign(centers.size(), -1);
		for (int i = 0; i < n; ++i) owners[vertices[i]] = i;
	}
	ld radius() const { return packingRadius; }
	const Pt& point(int i) const { return centers[vertices[i]]; }
	void moveTo(int i, const Pt& p) {
		if (!fits(p)) return;
		size_t target;
		if (finite) {
			const auto [id, distance] = centers.nearest(p);
			if (!(distance < diameter * (1 - 1e-9L))) return;
			target = id;
		} else target = centers.snap(p, diameter);
		if (target == owners.size()) owners.push_back(-1);
		const size_t old = vertices[i];
		const int other = owners[target];
		if (other >= 0) vertices[other] = old;
		vertices[i] = target;
		std::swap(owners[target], owners[old]);
	}
};

Pt solveBlock(Frame h, Pt rhs) {
	// Cholesky on the small intrinsic Hessian. Fall back to a gradient
	// direction if positive curvature makes the Newton model indefinite.
	const size_t dim = rhs.size();
	for (size_t i = 0; i < dim; ++i) {
		for (size_t j = 0; j <= i; ++j) {
			ld value = h[i][j];
			for (size_t k = 0; k < j; ++k) value -= h[i][k] * h[j][k];
			if (i == j) {
				if (!(value > 0)) return rhs / std::max(1.0L, std::abs(h[i][i]));
				h[i][j] = std::sqrt(value);
			} else h[i][j] = value / h[j][j];
		}
	}
	for (size_t i = 0; i < dim; ++i) {
		for (size_t k = 0; k < i; ++k) rhs[i] -= h[i][k] * rhs[k];
		rhs[i] /= h[i][i];
	}
	for (size_t i = dim; i-- > 0;) {
		for (size_t k = i + 1; k < dim; ++k) rhs[i] -= h[k][i] * rhs[k];
		rhs[i] /= h[i][i];
	}
	return rhs;
}

template<class Grid>
void optimize(Grid& grid, const Space& space, const Graph& graph, uint64_t steps,
		uint32_t seed, bool denoise, ld diameter) {
	std::mt19937 rng(seed);
	std::seed_seq noiseSeed{seed, uint32_t(1)};
	std::mt19937 noiseRng(noiseSeed);
	std::uniform_int_distribution<int> vertex(0, graph.vertexCount() - 1);
	std::normal_distribution<ld> gaussian;
	std::uniform_real_distribution<double> angle(0, 2 * std::acos(-1.0));
	const int dim = space.dimension();
	for (uint64_t step = 0; step < steps; ++step) {
		const int i = vertex(rng);
		const Pt p = grid.point(i);
		const Frame frame = space.orthonormalFrame(p);
		Frame h(dim, Pt(dim));
		Pt rhs(dim);
		for (int j : graph.neighbors(i)) {
			if (i == j) continue;
			const Pt& q = grid.point(j);
			const Pt radial = space.logMap(p, q);
			const ld d = space.tangentNorm(p, radial);
			for (int col = 0; col < dim; ++col) {
				rhs[col] += d * space.tangentProd(p, radial, frame[col]);
				const Pt hv = space.cubicDistanceHessian(p, q, frame[col]);
				for (int row = col; row < dim; ++row)
					h[row][col] += space.tangentProd(p, frame[row], hv);
			}
		}
		if (h[0][0] == 0) continue;
		if (denoise && std::inner_product(rhs.begin(), rhs.end(), rhs.begin(), 0.0L) < 1e-9L) continue;
		Pt coeff = solveBlock(h, rhs);
		if (!denoise) {
			const ld amplitude = 1.5L * diameter * (steps == 1 ? 1 : ld(steps - 1 - step) / (steps - 1));
			Pt noise(dim);
			if (dim == 2) {
				const double theta = angle(noiseRng);
				noise = {std::cos(theta), std::sin(theta)};
			} else {
				ld normSq = 0;
				do {
					normSq = 0;
					for (ld& x : noise) { x = gaussian(noiseRng); normSq += x * x; }
				} while (normSq == 0);
				noise = noise / std::sqrt(normSq);
			}
			coeff += noise * amplitude;
		}
		Pt tangent(dim);
		for (int a = 0; a < dim; ++a) tangent += frame[a] * coeff[a];
		// At large radii a finite chart coordinate can still be too ill-conditioned
		// to represent the proposed geodesic. Only snap representable steps.
		const ld stepLength = space.tangentNorm(p, tangent);
		if (!std::isfinite(stepLength))
			throw InitialPlacementError("cn: nonfinite Newton step at update " + std::to_string(step)
				+ ", vertex " + std::to_string(i));
		const Pt target = space.expMap(p, tangent);
		if (!space.isValid(target)) continue;
		if (!space.hasEuclideanCoordinates()) {
			const ld traveled = space.dist(p, target);
			if (!std::isfinite(traveled) || std::abs(traveled - stepLength) > 1e-7L * (1 + stepLength))
				continue;
		}
		grid.moveTo(i, target);
	}
}

// Search along geodesic rays using the same full FR energy as the solver.
// Nonlinear distance scaling on curved spaces rules out the planar closed form.
void placeGeodesic(Embedding& emb, const Space& space, const BorderPolicy& border,
		const std::vector<int32_t>& sides, uint32_t seed, uint64_t steps, bool denoise, ld k, bool finiteGrid) {
	const Pt origin(space.dimension(), 0);
	ld spacing = 1;
	if (!sides.empty()) {
		// The metric ball of radius clearance about the origin is inside the box.
		spacing = std::min(spacing, space.boxClearance(origin, sides) /
			(2 * std::ceil(std::pow(2.0L * emb.size(), 1.0L / space.dimension()))));
	}
	GeodesicGrid grid(space, sides, emb.size(), seed, spacing, finiteGrid);
	optimize(grid, space, emb.getGraph(), steps, seed, denoise, spacing);
	std::vector<Pt> best, rays;
	for (int i = 0; i < emb.size(); ++i) {
		best.push_back(grid.point(i));
		rays.push_back(space.logMap(origin, best.back()));
	}
	const FaRProblem problem{emb.getGraph(), space, border, k};
	if (sides.empty() && emb.getGraph().edgeCount() && emb.size() > 1) {
		ld bestEnergy = problem.energy(best);
		auto probe = [&](ld scale) {
			std::vector<Pt> trial;
			for (const Pt& ray : rays) {
				Pt p = space.expMap(origin, ray * scale);
				if (!space.isValid(p) || (finiteGrid && space.dist(origin, p) > grid.radius())) return false;
				trial.push_back(std::move(p));
			}
			const ld energy = problem.energy(trial);
			if (!std::isfinite(energy) || energy >= bestEnergy) return false;
			bestEnergy = energy;
			best.swap(trial);
			return true;
		};
		const ld ratio = probe(0.5L) ? 0.5L : 2.0L;
		ld scale = ratio == 2 ? 2 : 0.25L;
		while (probe(scale)) scale *= ratio;
	}
	for (int i = 0; i < emb.size(); ++i) emb.setPos(i, best[i]);
}

} // namespace

void CoordinateNewtonInitialPlacement::computeInitial(Embedding& emb, const Space& space,
		const BorderPolicy& border) const {
	if (space.dimension() <= 0 || emb.dimension() != space.dimension())
		throw InitialPlacementError("cn requires matching positive dimensions");
	const int n = emb.size();
	if (!n) return;
	if (n == 1) {
		emb.setPos(0, Pt(space.dimension(), 0));
		return;
	}
	const auto sides = border.domainVolume(space) > 0 ? border.placementSideSizes(space) : std::vector<int32_t>{};
	const uint64_t m = emb.getGraph().edgeCount();
	uint64_t steps = 0;
	if (m) {
		if (iterations_) steps = *iterations_;
		else {
			const uint64_t sweeps = uint64_t(n) * n / m;
			if (sweeps > std::numeric_limits<uint64_t>::max() / (2ULL * n))
				throw InitialPlacementError("cn update budget overflow: specify --cn-iterations");
			steps = 2ULL * n * sweeps;
		}
	}

	if (!(space.hasEuclideanCoordinates() && space.dimension() == 2)) {
		placeGeodesic(emb, space, border, sides, seed_, steps, denoise_, length_, finiteGrid_);
		return;
	}
	BallGrid grid(n, seed_, sides, finiteGrid_);
	optimize(grid, space, emb.getGraph(), steps, seed_, denoise_, 1);

	ld edgeCubes = 0;
	for (auto [i, j] : emb.getEdges()) {
		const auto a = grid.site(i), b = grid.site(j);
		const auto [x, y] = center({a.q - b.q, a.r - b.r});
		const ld d = std::hypot(x, y);
		edgeCubes += d * d * d;
	}
	ld scale = edgeCubes > 0 ? length_ * std::cbrt(ld(n) * (n - 1) / (2 * edgeCubes)) : 1;
	auto [xmin, ymin] = center(grid.site(0));
	double xmax = xmin, ymax = ymin;
	for (int i = 1; i < n; ++i) {
		const auto [x, y] = center(grid.site(i));
		xmin = std::min(xmin, x); xmax = std::max(xmax, x);
		ymin = std::min(ymin, y); ymax = std::max(ymax, y);
	}
	if (!sides.empty()) {
		scale = std::min(scale, ld(sides[0]) / (xmax - xmin + 1));
		scale = std::min(scale, ld(sides[1]) / (ymax - ymin + 1));
	}
	for (int i = 0; i < n; ++i) {
		const auto [x, y] = center(grid.site(i));
		emb.setPos(i, {scale * (x - (xmin + xmax) / 2), scale * (y - (ymin + ymax) / 2)});
	}
}
} // namespace gd
