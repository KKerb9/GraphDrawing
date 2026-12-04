#pragma once

#include <string>

#include "Config.h"
#include "../core/Embedding.h"
#include "../core/Errors.h"
#include "../metrics/Metrics.h"
#include "../spaces/Space.h"

namespace gd {

struct LayoutDebug;
struct SolverStats;

class EmbeddingWriterError : public GraphDrawingError {
public:
	using GraphDrawingError::GraphDrawingError;
};

void writeEmbeddingJson(
	const Config& cfg,
	const Embedding& res,
	const Space& drawingSpace,
	const Metrics& metrics,
	const std::vector<Pt>& initialCoords,
	const Embedding* initialView,
	const LayoutDebug* debug = nullptr,
	const SolverStats* stats = nullptr
);
        
} // namespace gd
