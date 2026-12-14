#include "InitialPlacement.h"
#include "../layouts/FruchtermanAndReingold.h"

namespace gd {

void ZeroInitialPlacement::computeInitial(
		Embedding& emb,
		const Space& space,
		const BorderPolicy& borderPolicy
) const {
        Pt coord(space.dimension(), 0.0);
        emb.curDim = space.dimension();
        for (int32_t v = 0; v < static_cast<int32_t>(emb.size()); v++) emb.setPos(v, coord);
}

void RandomInitialPlacement::computeInitial(
		Embedding& emb,
		const Space& space,
		const BorderPolicy& borderPolicy
) const {
        int32_t n = emb.size();
        for (int32_t i = 0; i < n; i++) {
                Pt cur = borderPolicy.randomPoint(space);
                emb.setPos(i, cur);
        }
}

namespace {

class ComboInitialPlacement final : public InitialPlacementStrategy {
public:
	ComboInitialPlacement(uint32_t seed, ld length, std::optional<uint64_t> iterations, bool denoise, bool finiteGrid)
		: cn_(seed, length, iterations, denoise, finiteGrid), length_(length) {}

	void computeInitial(Embedding& emb, const Space& space, const BorderPolicy& border) const override {
		Embedding uniform(emb.getGraph(), emb.dimension());
		UniformInitialPlacement{}.computeInitial(uniform, space, border);
		cn_.computeInitial(emb, space, border);
		const ld uniformEnergy = FruchtermanAndReingoldLayout::computeEnergy(uniform, space, border, length_);
		const ld cnEnergy = FruchtermanAndReingoldLayout::computeEnergy(emb, space, border, length_);
		if (uniformEnergy < cnEnergy) {
			for (int32_t v = 0; v < emb.size(); ++v) emb.setPos(v, uniform.getCoord(v));
		}
	}
private:
	CoordinateNewtonInitialPlacement cn_;
	ld length_;
};

void placeCellCenters(Embedding& emb, int32_t first, int32_t count, Pt& lower, Pt& upper) {
	if (count == 1) {
		emb.setPos(first, (lower + upper) / 2.0L);
		return;
	}

	size_t axis = 0;
	for (size_t i = 1; i < lower.size(); ++i) {
		if (upper[i] - lower[i] > upper[axis] - lower[axis]) axis = i;
	}

	// Split volume in proportion to the number of vertices on each side.
	const int32_t leftCount = count / 2;
	const ld low = lower[axis], high = upper[axis];
	const ld split = low + (high - low) * leftCount / count;
	upper[axis] = split;
	placeCellCenters(emb, first, leftCount, lower, upper);
	upper[axis] = high;
	lower[axis] = split;
	placeCellCenters(emb, first + leftCount, count - leftCount, lower, upper);
	lower[axis] = low;
}

} // namespace

void UniformInitialPlacement::computeInitial(
		Embedding& emb,
		const Space& space,
		const BorderPolicy& borderPolicy
) const {
	if (emb.size() == 0) return;
	if (space.dimension() <= 0 || emb.dimension() != space.dimension()) {
		throw InitialPlacementError("uniform: expected matching positive dimensions");
	}
	const auto sides = borderPolicy.placementSideSizes(space);
	Pt lower(sides.size()), upper(sides.size());
	for (size_t i = 0; i < sides.size(); ++i) {
		upper[i] = sides[i] / 2.0L;
		lower[i] = -upper[i];
	}
	placeCellCenters(emb, 0, emb.size(), lower, upper);
}

InitialPlacementStrategyPtr createInitialPlacementStrategy(
	const std::string& name, uint32_t seed, ld length, std::optional<uint64_t> iterations, bool denoise, bool finiteGrid
) {
        if (name == "combo") return std::make_unique<ComboInitialPlacement>(seed, length, iterations, denoise, finiteGrid);
        if (name == "cn") {
                return std::make_unique<CoordinateNewtonInitialPlacement>(seed, length, iterations, denoise, finiteGrid);
        } else if (name == "zero") {
                return std::make_unique<ZeroInitialPlacement>();
        } else if (name == "random") {
                return std::make_unique<RandomInitialPlacement>();
        } else if (name == "uniform") {
                return std::make_unique<UniformInitialPlacement>();
        } else {
                throw InitialPlacementError("Unknown initial placement strategy: " + name);
        }
}

} // namespace gd

