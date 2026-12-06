#pragma once

#include <cstdint>
#include <vector>

#include "FaRSolver.h"

namespace gd {

class FruchtermanAndReingoldLayout : public LayoutAlgorithm {
public:
	FruchtermanAndReingoldLayout();
	FruchtermanAndReingoldLayout(int32_t iters, ld c);
	FruchtermanAndReingoldLayout(
	int32_t iters,
	ld c,
	const std::string& solverName,
	const LBFGSOptions& options = {},
	const AdamOptions& adam = {},
	bool saveEnergy = false
);

        std::optional<SolverStats> computeLayout(
		Embedding& emb,
		const Space& space,
		const BorderPolicy& borderPolicy,
		LayoutDebug* debug = nullptr
	) const override;

        void computeLayoutTest(
                Embedding& emb,
                const Space& space,
                const BorderPolicy& borderPolicy,
                LayoutDebug* debug = nullptr
        ) const;

        void computeLayoutEuclideanOld(
                Embedding& emb,
                const Space& space,
                const std::vector<int32_t>& figSize
        ) const;
private:
	int32_t ITERS;
	ld C;
	bool saveEnergy;
	std::shared_ptr<const FaRSolver> solver;
};

} // namespace gd
