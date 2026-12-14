#pragma once

#include <cstdint>
#include <vector>
#include <optional>

#include "template.h"
#include "Embedding.h"
#include "Errors.h"
#include "borderPolicy/BorderPolicy.h"
#include "../spaces/Space.h"

namespace gd {

class InitialPlacementError : public GraphDrawingError {
public:
	using GraphDrawingError::GraphDrawingError;
};

class InitialPlacementStrategy {
public:
	virtual ~InitialPlacementStrategy() = default;

	virtual void computeInitial(
		Embedding& emb,
		const Space& space,
		const BorderPolicy& borderPolicy
	) const = 0;
};

class ZeroInitialPlacement final : public InitialPlacementStrategy {
public:
        explicit ZeroInitialPlacement() = default;

	void computeInitial(
		Embedding& emb,
		const Space& space,
		const BorderPolicy& borderPolicy
	) const override;
};

class RandomInitialPlacement final : public InitialPlacementStrategy {
public:
        explicit RandomInitialPlacement() = default;

	void computeInitial(
		Embedding& emb,
		const Space& space,
		const BorderPolicy& borderPolicy
	) const override;
};

class UniformInitialPlacement final : public InitialPlacementStrategy {
public:
	explicit UniformInitialPlacement() = default;

	void computeInitial(
		Embedding& emb,
		const Space& space,
		const BorderPolicy& borderPolicy
	) const override;
};

class CoordinateNewtonInitialPlacement final : public InitialPlacementStrategy {
public:
	CoordinateNewtonInitialPlacement(uint32_t seed, ld length, std::optional<uint64_t> iterations, bool denoise = false, bool finiteGrid = false)
		: seed_(seed), length_(length), iterations_(iterations), denoise_(denoise), finiteGrid_(finiteGrid) {}
	void computeInitial(Embedding&, const Space&, const BorderPolicy&) const override;
private:
	uint32_t seed_;
	ld length_;
	std::optional<uint64_t> iterations_;
	bool denoise_;
	bool finiteGrid_;
};

using InitialPlacementStrategyPtr = std::unique_ptr<InitialPlacementStrategy>;

InitialPlacementStrategyPtr createInitialPlacementStrategy(
	const std::string& name, uint32_t seed = 0, ld length = 1, std::optional<uint64_t> iterations = {}, bool denoise = false, bool finiteGrid = false
);

} // namespace gd

