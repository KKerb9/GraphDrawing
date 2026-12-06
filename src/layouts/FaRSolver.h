#pragma once

#include "FaRProblem.h"
#include "AdamOptions.h"
#include "LBFGSOptions.h"

namespace gd {

class FaRSolver {
public:
	virtual ~FaRSolver() = default;
	virtual std::optional<SolverStats> solve(
		Embedding& emb,
		const FaRProblem& problem,
		int32_t maxIters,
		LayoutDebug* debug,
		bool saveEnergy = false
	) const = 0;
};

std::shared_ptr<const FaRSolver> createFaRSolver(
	const std::string& name,
	const LBFGSOptions& options = {},
	const AdamOptions& adam = {}
);

} // namespace gd
