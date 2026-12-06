#pragma once

#include "FaRSolver.h"

namespace gd {

class LBFGSSolver final : public FaRSolver {
public:
	explicit LBFGSSolver(const LBFGSOptions& options) : options(options) {}

	std::optional<SolverStats> solve(
		Embedding& emb,
		const FaRProblem& problem,
		int32_t maxIters,
		LayoutDebug* debug,
		bool saveEnergy = false
	) const override;

private:
	LBFGSOptions options;
};

} // namespace gd
