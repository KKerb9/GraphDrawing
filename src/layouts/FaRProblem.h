#pragma once

#include "Layout.h"

namespace gd {

struct FaRProblem {
	const Graph& graph;
	const Space& space;
	const BorderPolicy& borderPolicy;
	ld k;

	ld energy(const std::vector<Pt>& coords) const;
	std::vector<Pt> computeForces(const std::vector<Pt>& coords, LayoutDebug* debug = nullptr) const;
};

} // namespace gd
