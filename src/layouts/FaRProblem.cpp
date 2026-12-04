#include "FaRProblem.h"

#include <limits>

namespace gd {

ld FaRProblem::energy(const std::vector<Pt>& coords) const {
	ld repulsive = 0, attractive = 0;
	for (int32_t i = 0; i < graph.vertexCount(); ++i) {
		if (!space.isValid(coords[i])) return std::numeric_limits<ld>::infinity();
	}
	for (int32_t i = 0; i < graph.vertexCount(); ++i) {
		for (int32_t j = i + 1; j < graph.vertexCount(); ++j) {
			if (coords[i] == coords[j]) return std::numeric_limits<ld>::infinity();
			repulsive += std::log(space.dist(coords[i], coords[j]));
		}
	}
	for (const auto& [i, j] : graph.edges()) {
		if (i == j) continue;
		const ld d = space.dist(coords[i], coords[j]);
		attractive += d * d * d;
	}
	return attractive / (3 * k) - k * k * repulsive;
}


std::vector<Pt> FaRProblem::computeForces(const std::vector<Pt>& coords, LayoutDebug* debug) const {
	const int32_t n = graph.vertexCount();
	if (coords.size() != static_cast<size_t>(n)) {
		throw LayoutError("FaR: expected one position per vertex");
	}
	const Comparator cmp(1e-12);
	std::vector<Pt> disp(n, Pt(space.dimension(), 0.0L));

	auto repel = [ & ](int32_t from, int32_t to) {
		const Pt direction = space.logMap(coords[from], coords[to]);
		const ld distance = space.tangentNorm(coords[from], direction);
		if (cmp.sgn(distance)) {
			disp[from] -= direction / distance * (k * k / distance);
		}
	};
	for (int32_t i = 0; i < n; ++i) {
		for (int32_t j = i + 1; j < n; ++j) {
			repel(i, j);
			repel(j, i);
		}
	}

	if (debug) {
		debug->repulsive = disp;
		debug->attractive.assign(n, Pt(space.dimension(), 0.0L));
	}
	auto attract = [ & ](int32_t from, int32_t to) {
		const Pt direction = space.logMap(coords[from], coords[to]);
		const ld distance = space.tangentNorm(coords[from], direction);
		if (cmp.sgn(distance)) {
			const Pt force = direction / distance * (distance * distance / k);
			disp[from] += force;
			if (debug) debug->attractive[from] += force;
		}
	};
	for (const auto& [i, j] : graph.edges()) {
		attract(i, j);
		attract(j, i);
	}
	return disp;
}

} // namespace gd
