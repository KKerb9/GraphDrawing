#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../core/template.h"
#include "../core/Embedding.h"
#include "../core/Errors.h"
#include "../borderPolicy/BorderPolicy.h"
#include "../spaces/Space.h"

namespace gd {

class LayoutError : public GraphDrawingError {
public:
	using GraphDrawingError::GraphDrawingError;
};

struct SolverStats {
	explicit SolverStats(bool saveEnergy = false) {
		if (saveEnergy) energyHistory.emplace();
	}

	std::optional<std::vector<ld>> energyHistory;
	int32_t acceptedSteps = 0;
	int64_t energyEvaluations = 0;
	int64_t gradientEvaluations = 0;
	std::optional<ld> finalEnergy;
	std::string stopReason = "iterationLimit";
};

struct LayoutDebug {
	std::optional<ld> temperature;
	std::vector<Pt> attractive;
	std::vector<Pt> repulsive;
	std::vector<Pt> disp;
};

class LayoutAlgorithm {
public:
	explicit LayoutAlgorithm(std::string name);

	virtual ~LayoutAlgorithm() = default;

	std::string name() const;

	virtual ld idealLength(const Embedding&, const Space&, const BorderPolicy&) const { return 1; }

	virtual std::optional<SolverStats> computeLayout(
		Embedding& emb,
		const Space& space,
		const BorderPolicy& borderPolicy,
		LayoutDebug* debug = nullptr
	) const = 0;

protected:
	std::string _name;
};

using LayoutAlgorithmPtr = std::unique_ptr<LayoutAlgorithm>;

LayoutAlgorithmPtr createLayoutAlgorithm(const std::string& name, bool saveEnergy = false);

} // namespace gd
