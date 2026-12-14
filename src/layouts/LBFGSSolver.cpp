#include "LBFGSSolver.h"

#include <algorithm>
#include <cmath>

namespace gd {
namespace {

using Field = std::vector<Pt>;

struct Correction {
	Field s, y;
	ld rho = 0;
};

void addScaled(
	Field& target,
	const Field& source,
	ld factor
) {
	for (size_t i = 0; i < target.size(); ++i)
		for (size_t j = 0; j < target[i].size(); ++j)
			target[i][j] += factor * source[i][j];
}

void scale(Field& field, ld factor) {
	for (Pt& v : field)
		for (ld& x : v) x *= factor;
}

} // namespace

std::optional<SolverStats> LBFGSSolver::solve(
	Embedding& emb,
	const FaRProblem& problem,
	int32_t maxIters,
	LayoutDebug* debug,
	bool saveEnergy
) const {
	const bool bounded = problem.borderPolicy.name() == "poly";
	if (bounded && problem.space.name() != "euclidean")
		throw LayoutError("FaR lbfgs with poly requires Euclidean space");
	if (debug) *debug = {};
	SolverStats stats(saveEnergy);
	if (maxIters <= 0) return stats;
	if (emb.size() < 2) {
		stats.finalEnergy = 0;
		stats.stopReason = "gradTol";
		return stats;
	}

	const Space& space = problem.space;
	const Field& x = emb.getCoords();
	const bool cartesian = space.hasCartesianFrame();
	auto prod = [&](const Field& at, const Field& u, const Field& v) {
		ld sum = 0;
		for (size_t i = 0; i < at.size(); ++i)
			sum += space.tangentProd(at[i], u[i], v[i]);
		return sum;
	};
	stats.finalEnergy = problem.energy(x);
	++stats.energyEvaluations;
	if (!std::isfinite(*stats.finalEnergy))
		throw LayoutError("FaR lbfgs: initial energy must be finite; use distinct uniform or random positions");

	LayoutDebug current;
	Field force = problem.computeForces(x, debug ? &current : nullptr);
	++stats.gradientEvaluations;
	const size_t capacity = std::min(options.history, maxIters);
	std::vector<Correction> history(capacity);
	size_t first = 0, count = 0;
	auto entry = [&](size_t i) -> Correction& { return history[(first + i) % capacity]; };
	std::vector<ld> alpha(capacity);
	Field direction, trial(x.size()), s, y;
	ld gamma = 1;

	const auto sides = bounded ? problem.borderPolicy.placementSideSizes(space) : std::vector<int32_t>{};
	auto restrictDirection = [&](Field& field) {
		for (size_t i = 0; i < x.size(); ++i)
			for (size_t j = 0; j < sides.size(); ++j) {
				const ld limit = sides[j] / 2.0L;
				if ((x[i][j] >= limit && field[i][j] > 0) || (x[i][j] <= -limit && field[i][j] < 0))
					field[i][j] = 0;
			}
	};
	while (true) {
		direction = force;
		if (bounded) restrictDirection(direction);
		const ld normSq = prod(x, direction, direction);
		if (!std::isfinite(normSq)) throw LayoutError("FaR lbfgs: nonfinite gradient norm at accepted point");
		if (normSq <= emb.size() * options.gradTol * options.gradTol) {
			stats.stopReason = "gradTol";
			break;
		}
		if (stats.acceptedSteps == maxIters) break;

		// force = -grad, so applying the inverse Hessian gives a descent direction.
		for (size_t i = count; i-- > 0;) {
			const auto& h = entry(i);
			alpha[i] = h.rho * prod(x, h.s, direction);
			addScaled(direction, h.y, -alpha[i]);
		}
		scale(direction, gamma);
		for (size_t i = 0; i < count; ++i) {
			const auto& h = entry(i);
			ld beta = h.rho * prod(x, h.y, direction);
			addScaled(direction, h.s, alpha[i] - beta);
		}
		if (bounded) restrictDirection(direction);
		ld slope = -prod(x, force, direction);
		if (!std::isfinite(slope) || !(slope < 0)) {
			count = 0;
			gamma = 1;
			direction = force;
			if (bounded) restrictDirection(direction);
			slope = -normSq;
		}

		ld step = 1;
		bool accepted = false;
		for (int probe = 0; probe < options.maxLineSearch; ++probe, step *= 0.5L) {
			ld predicted = step * slope;
			if (bounded) predicted = 0;
			bool validTrial = true;
			for (size_t i = 0; i < x.size(); ++i) {
				trial[i] = space.expMap(x[i], direction[i] * step);
				if (!space.isValid(trial[i])) {
					validTrial = false;
					break;
				}
				if (bounded) {
					for (size_t j = 0; j < sides.size(); ++j) {
						const ld limit = sides[j] / 2.0L;
						trial[i][j] = std::clamp(trial[i][j], -limit, limit);
						predicted -= force[i][j] * (trial[i][j] - x[i][j]);
					}
				}
			}
			if (!validTrial || (bounded && !(predicted < 0))) continue;
			const ld energy = problem.energy(trial);
			++stats.energyEvaluations;
			if (std::isfinite(energy) && energy <= *stats.finalEnergy + 1e-4L * predicted) {
				stats.finalEnergy = energy;
				accepted = true;
				break;
			}
		}
		if (!accepted) {
			// A correction from another active set can fail on the projected path.
			// Retry from the same point along the feasible negative gradient.
			if (bounded && count > 0) {
				count = 0;
				gamma = 1;
				continue;
			}
			stats.stopReason = "lineSearchFailed";
			break;
		}
		++stats.acceptedSteps;
		if (saveEnergy) stats.energyHistory->push_back(*stats.finalEnergy);
		if (debug) {
			*debug = std::move(current);
			debug->disp = force;
		}
		Field nextForce = problem.computeForces(trial, debug ? &current : nullptr);
		++stats.gradientEvaluations;

		if (stats.acceptedSteps < maxIters) {
			auto transport = [&](Field& field) {
				if (!cartesian)
					for (size_t i = 0; i < x.size(); ++i)
						field[i] = space.transport(x[i], trial[i], field[i]);
			};
			for (size_t i = 0; i < count; ++i) {
				transport(entry(i).s);
				transport(entry(i).y);
			}
			s = direction;
			if (bounded) {
				for (size_t i = 0; i < x.size(); ++i) s[i] = trial[i] - x[i];
			} else scale(s, step);
			transport(s);
			y.swap(force);
			transport(y);
			addScaled(y, nextForce, -1);
			const ld sy = prod(trial, s, y);
			const ld yy = prod(trial, y, y);
			if (sy > 1e-10L * std::sqrt(prod(trial, s, s) * yy)) {
				if (count == capacity) {
					first = (first + 1) % capacity;
					--count;
				}
				auto& h = entry(count++);
				h.s.swap(s);
				h.y.swap(y);
				h.rho = 1 / sy;
				gamma = sy / yy;
			}
		}
		for (int32_t i = 0; i < emb.size(); ++i) emb.setPos(i, trial[i]);
		force = std::move(nextForce);
	}
	return stats;
}

} // namespace gd
