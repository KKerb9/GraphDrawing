#include "LBFGSSolver.h"

#include <algorithm>
#include <utility>

namespace gd {

namespace {

void recordIteration(SolverStats& stats, ld energy) {
	stats.energyHistory->push_back(energy);
	stats.finalEnergy = energy;
	stats.acceptedSteps++;
	stats.energyEvaluations++;
	stats.gradientEvaluations++;
}

class DefaultFaRSolver final : public FaRSolver {
public:
	std::optional<SolverStats> solve(
		Embedding& emb,
		const FaRProblem& problem,
		int32_t maxIters,
		LayoutDebug* debug,
		bool saveEnergy
	) const override {
		std::optional<SolverStats> stats;
		if (saveEnergy) stats.emplace(true);
		if (debug) *debug = {};
		if (emb.size() == 0) return stats;

		const Comparator cmp(1e-12);
		ld temperature = problem.k;
		for (int32_t it = 0; it < maxIters; ++it) {
			LayoutDebug* capture = it == maxIters - 1 ? debug : nullptr;
			auto disp = problem.computeForces(emb.getCoords(), capture);
			for (int32_t v = 0; v < emb.size(); ++v) {
				const Pt& pos = emb.getCoord(v);
				const ld length = problem.space.tangentNorm(pos, disp[v]);
				if (cmp.sgn(length) == 0) continue;

				const Pt step = (disp[v] / length) * std::min(length, temperature);
				const Pt next = problem.space.expMap(pos, step);
				emb.setPos(v, problem.borderPolicy.normalizePoint(problem.space, next));
			}
			if (stats) recordIteration(*stats, problem.energy(emb.getCoords()));
			if (capture) {
				capture->temperature = temperature;
				capture->disp = std::move(disp);
			}
			temperature *= (4LL * it <= maxIters) ? 0.85 : 0.95;
		}
		return stats;
	}
};

class AdamFaRSolver final : public FaRSolver {
	const AdamOptions options;
public:
	explicit AdamFaRSolver(const AdamOptions& options) : options(options) {}

	std::optional<SolverStats> solve(
		Embedding& emb,
		const FaRProblem& problem,
		int32_t maxIters,
		LayoutDebug* debug,
		bool saveEnergy
	) const override {
		std::optional<SolverStats> stats;
		if (saveEnergy) stats.emplace(true);
		if (debug) *debug = {};
		if (emb.size() == 0 || maxIters <= 0) return stats;

		constexpr ld beta1 = 0.9L, beta2 = 0.999L, eps = 1e-8L;
		const Space& space = problem.space;
		const bool cartesian = space.hasCartesianFrame();
		const int32_t dim = emb.dimension();
		const size_t stride = cartesian ? dim : 1;
		std::vector<Pt> momentum(emb.size(), Pt(dim));
		std::vector<ld> variance(emb.size() * stride);
		Pt step(dim);
		ld bias1 = 0, bias2 = 0;

		for (int32_t it = 0; it < maxIters; ++it) {
			const bool last = it == maxIters - 1;
			LayoutDebug* capture = last ? debug : nullptr;
			auto forces = problem.computeForces(emb.getCoords(), capture);
			// bias = 1 - beta^(it+1), shared by all vertices.
			bias1 += (1 - beta1) * (1 - bias1);
			bias2 += (1 - beta2) * (1 - bias2);
			const ld rate = options.learningRate(it, maxIters) / bias1;
			const ld invBias2 = 1 / bias2;
			for (int32_t v = 0; v < emb.size(); ++v) {
				const Pt& pos = emb.getCoord(v);
				const Pt& force = forces[v];
				Pt& m = momentum[v];
				ld* second = variance.data() + v * stride;
				if (cartesian) {
					for (int32_t j = 0; j < dim; ++j) {
						m[j] += (1 - beta1) * (force[j] - m[j]);
						second[j] = beta2 * second[j] + (1 - beta2) * force[j] * force[j];
						step[j] = rate * m[j] / (std::sqrt(second[j] * invBias2) + eps);
					}
				} else {
					const ld norm = space.tangentNorm(pos, force);
					*second = beta2 * *second + (1 - beta2) * norm * norm;
					const ld scale = rate / (std::sqrt(*second * invBias2) + eps);
					for (int32_t j = 0; j < dim; ++j) {
						m[j] += (1 - beta1) * (force[j] - m[j]);
						step[j] = scale * m[j];
					}
				}
				const Pt next = problem.borderPolicy.normalizePoint(space, space.expMap(pos, step));
				if (!cartesian && !last) m = space.transport(pos, next, m);
				emb.setPos(v, next);
			}
			if (stats) recordIteration(*stats, problem.energy(emb.getCoords()));
			if (capture) capture->disp = std::move(forces);
		}
		return stats;
	}
};

} // namespace

std::shared_ptr<const FaRSolver> createFaRSolver(
	const std::string& name,
	const LBFGSOptions& options,
	const AdamOptions& adam
) {
	if (name == "default") return std::make_shared<DefaultFaRSolver>();
	if (name == "adam") return std::make_shared<AdamFaRSolver>(adam);
	if (name == "lbfgs") {
		return std::make_shared<LBFGSSolver>(options);
	}
	throw LayoutError("FaR: unknown solver '" + name + "' (expected default, adam or lbfgs)");
}

} // namespace gd
