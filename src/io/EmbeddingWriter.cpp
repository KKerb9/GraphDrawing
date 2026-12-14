#include "EmbeddingWriter.h"
#include "../layouts/Layout.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>

namespace gd {

void checkOutDir(const std::string& path) {
	std::filesystem::path dir = std::filesystem::path(path).parent_path();
	if (dir.empty()) {
		return;
	}
	if (!std::filesystem::exists(dir)) {
		std::filesystem::create_directories(dir);
	}
}

static void writeNodes(std::ostream& out, const char* key, const Embedding& res) {
	out << "  \"" << key << "\": [\n";
	const auto& coords = res.getCoords();
	int32_t n = res.size();
	for (int32_t i = 0; i < n; i++) {
		const auto& c = coords[i];
		out << "    {\"id\": " << i << ", \"x\": " << std::fixed << std::setprecision(6) << c[0] << ", \"y\": " << c[1];
		if (res.dimension() == 3) {
			out << ", \"z\": " << std::fixed << std::setprecision(6) << c[2];
		}
		out << "}";
		out.unsetf(std::ios::floatfield);
		if (i + 1 < n) {
			out << ",";
		}
		out << "\n";
	}
	out << "  ],\n";
}

static void writeVector(std::ostream& out, const Pt& point) {
	out << "[";
	for (size_t axis = 0; axis < point.size(); ++axis) {
		if (axis) out << ", ";
		out << point[axis];
	}
	out << "]";
}

static void writeLayoutDebug(std::ostream& out, const LayoutDebug& debug) {
	if (debug.disp.empty()) {
		out << "  \"T\": null,\n  \"layoutDisp\": null,\n";
		return;
	}
	out << std::defaultfloat << std::setprecision(std::numeric_limits<ld>::max_digits10);
	out << "  \"T\": ";
	if (debug.temperature) out << *debug.temperature;
	else out << "null";
	out << ",\n  \"layoutDisp\": [";
	for (size_t v = 0; v < debug.disp.size(); ++v) {
		out << (v ? ",\n" : "\n") << "    {\"attractive\": ";
		writeVector(out, debug.attractive[v]);
		out << ", \"repulsive\": ";
		writeVector(out, debug.repulsive[v]);
		out << ", \"disp\": ";
		writeVector(out, debug.disp[v]);
		out << "}";
	}
	out << "\n  ],\n";
}

void writeEmbeddingJson(
		const Config& cfg,
		const Embedding& res,
		const Space& drawingSpace,
		const Metrics& metrics,
		const std::vector<Pt>& initialCoords,
		const Embedding* initialView,
		const LayoutDebug* debug,
	const SolverStats* stats
) {
	checkOutDir(cfg.outputPath);

	std::ofstream out(cfg.outputPath);
	if (!out) {
		throw EmbeddingWriterError("Failed to open output file: " + cfg.outputPath);
	}

	out << "{\n";
	out << "  \"graph_name\": \"" << cfg.graphName << "\",\n";
	out << "  \"algo\": \"" << cfg.algoName << "\",\n";
	out << "  \"space\": \"" << cfg.spaceName << "\",\n";
	out << "  \"drawing_space\": \"" << drawingSpace.name() << "\",\n";
	out << "  \"initial_placement\": \"" << cfg.initialPlacementName << "\",\n";
	if ((cfg.initialPlacementName == "cn" || cfg.initialPlacementName == "combo") && cfg.seedCN)
		out << "  \"seedCN\": " << *cfg.seedCN << ",\n";
	if (cfg.initialPlacementName == "cn" || cfg.initialPlacementName == "combo")
		out << "  \"finiteFrid\": " << (cfg.finiteGrid ? "true" : "false") << ",\n";
	if (cfg.initialPlacementName == "cn" || cfg.initialPlacementName == "combo") out << "  \"denoise\": " << (cfg.denoise ? "true" : "false") << ",\n";
	out << "  \"projection\": \"" << cfg.projectionName << "\",\n";
	out << "  \"seed\": " << cfg.seed << ",\n";
        out << "  \"dimension\": " << res.dimension() << ",\n";
	out << "  \"fig_size\": [";
	for (int32_t i = 0; i < static_cast<int32_t>(cfg.figSize.size()); i++) {
		if (i > 0) {
			out << ", ";
		}
		out << cfg.figSize[i];
	}
	out << "],\n";
	if (cfg.storeInitial) {
		out << "  \"initialCoords\": [" << std::setprecision(std::numeric_limits<ld>::max_digits10);
		for (size_t v = 0; v < initialCoords.size(); ++v) {
			out << (v ? ",\n    " : "\n    ");
			writeVector(out, initialCoords[v]);
		}
		out << "\n  ],\n";
	}
	if (stats) {
		out << "  \"solverStats\": {\"acceptedSteps\": " << stats->acceptedSteps
		    << ", \"energyEvaluations\": " << stats->energyEvaluations
		    << ", \"gradientEvaluations\": " << stats->gradientEvaluations
		    << ", \"stopReason\": \"" << stats->stopReason << "\", \"finalEnergy\": ";
		if (stats->finalEnergy && std::isfinite(*stats->finalEnergy)) out << std::setprecision(std::numeric_limits<ld>::max_digits10) << *stats->finalEnergy;
		else out << "null";
		out << "},\n";
		if (stats->energyHistory) {
			out << "  \"energyHistory\": [" << std::setprecision(std::numeric_limits<ld>::max_digits10);
			for (size_t i = 0; i < stats->energyHistory->size(); i++) {
				ld energy = (*stats->energyHistory)[i];
				out << (i ? ", " : "") << "[" << i + 1 << ", ";
				if (std::isfinite(energy)) out << energy;
				else out << "null";
				out << "]";
			}
			out << "],\n";
		}
	}
	if (debug) writeLayoutDebug(out, *debug);
	if (initialView) writeNodes(out, "initialNodes", *initialView);
	writeNodes(out, "nodes", res);
	out << "  \"edges\": [\n";
	{
		const auto& edges = res.getGraph().edges();
		int32_t n = static_cast<int32_t>(edges.size());
		for (int32_t i = 0; i < n; i++) {
			out << "    [" << edges[i].first << ", " << edges[i].second << "]";
			if (i + 1 < n) {
				out << ",";
			}
			out << "\n";
		}
	}
	out << "  ],\n";
        out << std::fixed << std::setprecision(6);
	out << "  \"metrics\": {\n";
	out << "    \"volume\": ";
	if (std::isfinite(metrics.volume)) out << metrics.volume;
	else out << "null";
	out << ",\n";
	out << "    \"minVertexDist\": " << metrics.minVertexDist << ",\n";
	out << "    \"maxVertexDist\": " << metrics.maxVertexDist << ",\n";
	out << "    \"avgVertexDist\": " << metrics.avgVertexDist << ",\n";
	out << "    \"minEdgeVertexDist\": " << metrics.minEdgeVertexDist << ",\n";
        out.unsetf(std::ios::floatfield);
	out << "    \"edgeCrossings\": " << metrics.edgeCrossings << ",\n";
        out << std::fixed << std::setprecision(6);
	out << "    \"minAngle\": " << metrics.minAngle << ",\n";
	out << "    \"maxAngle\": " << metrics.maxAngle << ",\n";
	out << "    \"density\": " << metrics.density << ",\n";
	out << "    \"imageScore\": " << 0 << "\n";
	out << "  }\n";
	out << "}\n";
}

} // namespace gd
