#pragma once

#include <cstdint>
#include <vector>

#include "Layout.h"

namespace gd {

class RandomLayout : public LayoutAlgorithm {
public:
	RandomLayout();

	std::optional<SolverStats> computeLayout(
		Embedding& emb,
		const Space& space,
		const BorderPolicy& borderPolicy,
		LayoutDebug* debug = nullptr
	) const override;
};

} // namespace gd
