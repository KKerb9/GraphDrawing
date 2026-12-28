#include "Config.h"
#include <charconv>
#include <cmath>

#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>

#include <chrono>

namespace gd {

const std::vector<std::string> ALGO_NAMES = {"random", "far"};
const std::vector<std::string> SPACE_NAMES = {"euclidean", "hyperbolic", "spherical"};
const std::vector<std::string> BORDER_POLICY_NAMES = {"default", "poly"};
const std::vector<std::string> INITIAL_PLACEMENT_NAMES = {"zero", "random", "uniform"};
const std::vector<std::string> PROJECTION_NAMES = {"identity", "orthogonal", "poincare", "kleinOrthogonal", "kleinBestView"};

bool contains(const std::vector<std::string>& list, const std::string& s) {
	for (const auto& x : list) {
		if (x == s) return true;
	}
	return false;
}

void printHelp() {
	std::cerr << "Options (defaults allow running with no arguments):\n";
	std::cerr << "\t--graph <name> (default: SmallGraph)\n";
	std::cerr << "\t--algo <name> (";
	for (const auto& n : ALGO_NAMES) std::cerr << n << ", ";
	std::cerr << "; default: random; far = Fruchterman-Reingold, prompts for ITERS/C/solver on stdin)\n";
	std::cerr << "\t--space <name> (";
	for (const auto& n : SPACE_NAMES) std::cerr << n << ", ";
	std::cerr << "; default: euclidean)\n";
	std::cerr << "\t--borderPolicy <name> (";
	for (const auto& n : BORDER_POLICY_NAMES) std::cerr << n << ", ";
	std::cerr << "; default: default; params are read from stdin depending on border policy model)\n";
	std::cerr << "\t--initial-placement <name> (";
	for (const auto& n : INITIAL_PLACEMENT_NAMES) std::cerr << n << ", ";
	std::cerr << "; default: random for spherical, otherwise zero)\n";
	std::cerr << "\t--debugLayout include final iteration temperature and forces in the output JSON\n";
	std::cerr << "\t--saveEnergy include FaR energy after each completed iteration in the output JSON\n";
	std::cerr << "\t--storeInitial include coordinates before layout in the output JSON\n";
	std::cerr << "\t--projection <name> (";
	for (const auto& n : PROJECTION_NAMES) std::cerr << n << ", ";
	std::cerr << "; default: orthogonal for spherical, poincare for H2, otherwise identity or orthogonal)\n";
	std::cerr << "\t--dim computation dimension (default: 2, spherical S^n uses n+1 coordinates)\n";
	std::cerr << "\t--space spherical requires --algo random --borderPolicy default "
	             "--initial-placement random --projection orthogonal (defaults for spherical)\n";
	std::cerr << "\t--2d final visualization dimension is 2 (default)\n";
	std::cerr << "\t--3d final visualization dimension is 3\n";
	std::cerr << "\t--FS <n1,n2,...> result figure size: exactly <final dimension> integers (default: 100 each)\n";
	std::cerr << "\t--seed <uint32> random seed (default: random)\n";
	std::cerr << "\t--cameraCandidates <int> cameras for kleinBestView (default: 1000)\n";
	std::cerr << "\t--dataset <path> (default: samples/dataset.json)\n";
	std::cerr << "\t--output <path> (default: out/<graph>_<algo>.json)\n";
	std::cerr << "\t--help\n";
	std::cerr << "--algo far: one line after start: --C x --I n --solver default|adam|lbfgs [--saveEnergy] (adam: --lr 0.001 --lrSchedule constant|timeDecay|cosine|oneCycle, --s0, --minRatio, --peakFraction; lbfgs: --history 10 --maxLineSearch 20 --gradTol 1e-6) or empty = defaults (FigSize via --FS)\n";
}

constexpr int32_t kDefaultFaRIters = 100;
constexpr long double kDefaultFaRC = 1.0;
constexpr int32_t kDefaultFaRFigSide = 100;

std::vector<int32_t> parseFigSize(std::string s, int32_t dim) {
	for (char& ch : s) {
		if (ch == ',') ch = ' ';
	}
	std::istringstream ss(s);
	std::vector<int32_t> out;
	int32_t x = 0;
	for (int i = 0; i < dim; i++) {
		if (!(ss >> x)) {
			throw ConfigError("--FS: need " + std::to_string(dim) + " numbers");
		}
		out.push_back(x);
	}
	std::string extra;
	if (ss >> extra) {
		throw ConfigError("--FS: too many numbers");
	}
	return out;
}

std::vector<long double> parseBorderSideSizes(std::string data, int32_t dim) {
	if (data.size() >= 2 && data.front() == '"' && data.back() == '"') {
		data = data.substr(1, data.size() - 2);
	}
	for (char& ch : data) {
		if (ch == ',') ch = ' ';
	}
	std::istringstream ss(data);
	std::vector<long double> out;
	long double x = 0.0L;
	for (int i = 0; i < dim; i++) {
		if (!(ss >> x)) {
			throw ConfigError("BorderPolicy: need " + std::to_string(dim) + " side sizes");
		}
		out.push_back(x);
	}
	std::string extra;
	if (ss >> extra) {
		throw ConfigError("BorderPolicy: too many side sizes");
	}
	return out;
}

bool Config::isValid() const {
	// std::cerr << graphName << ' ' << algoName << ' ' << spaceName << ' ' << initialPlacementName << ' ' << projectionName << '\n';
	return !graphName.empty()
		&& contains(ALGO_NAMES, algoName)
		&& contains(SPACE_NAMES, spaceName)
		&& contains(BORDER_POLICY_NAMES, borderPolicyName)
		&& contains(INITIAL_PLACEMENT_NAMES, initialPlacementName)
		&& contains(PROJECTION_NAMES, projectionName);
}

Config parseArgs(int argc, char** argv) {
	Config cfg;
	std::string figSizeArg;
	bool hasSeed = false;

	for (int i = 1; i < argc; i++) {
		const std::string arg = argv[i];
		if (arg == "--help") {
			printHelp();
			std::exit(0);
		}
		if (arg == "--graph") {
			if (i + 1 >= argc) throw ConfigError("--graph requires a value");
			cfg.graphName = argv[++i];
		} else if (arg == "--algo") {
			if (i + 1 >= argc) throw ConfigError("--algo requires a value");
			cfg.algoName = argv[++i];
		} else if (arg == "--space") {
			if (i + 1 >= argc) throw ConfigError("--space requires a value");
			cfg.spaceName = argv[++i];
		} else if (arg == "--borderPolicy") {
			if (i + 1 >= argc) throw ConfigError("--borderPolicy requires a value");
			cfg.borderPolicyName = argv[++i];
		} else if (arg == "--initial-placement") {
			if (i + 1 >= argc) throw ConfigError("--initial-placement requires a value");
			cfg.initialPlacementName = argv[++i];
			if (cfg.initialPlacementName.empty()) throw ConfigError("--initial-placement requires a value");
		} else if (arg == "--debugLayout") {
			cfg.debugLayout = true;
		} else if (arg == "--saveEnergy") {
			cfg.saveEnergy = true;
		} else if (arg == "--storeInitial") {
			cfg.storeInitial = true;
		} else if (arg == "--projection") {
			if (i + 1 >= argc) throw ConfigError("--projection requires a value");
			cfg.projectionName = argv[++i];
			if (cfg.projectionName.empty()) throw ConfigError("--projection requires a value");
		} else if (arg == "--dataset") {
			if (i + 1 >= argc) throw ConfigError("--dataset requires a value");
			cfg.datasetPath = argv[++i];
		} else if (arg == "--output") {
			if (i + 1 >= argc) throw ConfigError("--output requires a value");
			cfg.outputPath = argv[++i];
		} else if (arg == "--dim") {
			if (i + 1 >= argc) throw ConfigError("--dim requires a value");
			const std::string value = argv[++i];
			const char* start = value.data();
			const char* end = start + value.size();
			if (value.size() > 1 && value[0] == '+' && value[1] != '-') start++;
			auto parsed = std::from_chars(start, end, cfg.dimension);
			if (parsed.ec != std::errc{} || parsed.ptr != end)
				throw ConfigError("--dim must be an int32 value");
		} else if (arg == "--2d") {
			cfg.finalDimension = 2;
		} else if (arg == "--3d") {
			cfg.finalDimension = 3;
		} else if (arg == "--FS") {
			if (i + 1 >= argc) throw ConfigError("--FS requires a value");
			figSizeArg = argv[++i];
		} else if (arg == "--seed") {
			if (i + 1 >= argc) throw ConfigError("--seed requires a value");
			const std::string value = argv[++i];
			try {
				size_t parsed = 0;
				const unsigned long long seed = std::stoull(value, &parsed);
				if (parsed != value.size() || seed > std::numeric_limits<uint32_t>::max()) {
					throw ConfigError("--seed must be a uint32 value");
				}
				cfg.seed = static_cast<uint32_t>(seed);
				hasSeed = true;
			} catch (const ConfigError&) {
				throw;
			} catch (const std::exception&) {
				throw ConfigError("--seed must be a uint32 value");
			}
		} else if (arg == "--cameraCandidates") {
			if (i + 1 >= argc) throw ConfigError("--cameraCandidates requires a value");
			try {
				cfg.cameraCandidates = std::stoi(argv[++i]);
			} catch (const std::exception&) {
				throw ConfigError("--cameraCandidates must be an integer");
			}
			if (cfg.cameraCandidates <= 0) {
				throw ConfigError("--cameraCandidates must be positive");
			}
		} else {
			throw ConfigError("Unknown argument: " + arg);
		}
	}

	if (cfg.graphName.empty()) {
		cfg.graphName = "SmallGraph";
	}
	if (cfg.algoName.empty()) {
		cfg.algoName = "random";
	}
	if (cfg.spaceName.empty()) {
		cfg.spaceName = "euclidean";
	}
	if (cfg.borderPolicyName.empty()) {
		cfg.borderPolicyName = "default";
	}
	bool spherical = cfg.spaceName == "spherical";
	if (cfg.initialPlacementName.empty()) {
		cfg.initialPlacementName = spherical ? "random" : "zero";
	}
	if (cfg.datasetPath.empty()) {
		cfg.datasetPath = "samples/dataset.json";
	}
	if (cfg.outputPath.empty()) {
		cfg.outputPath = "out/" + cfg.graphName + "_" + cfg.algoName + ".json";
	}

	if (spherical) {
		if (cfg.dimension < 1 || cfg.dimension == std::numeric_limits<int32_t>::max())
			throw ConfigError("spherical: --dim must be between 1 and 2147483646");
		if (cfg.finalDimension > cfg.dimension + 1)
			throw ConfigError("spherical: final dimension > --dim + 1");
		if (cfg.projectionName.empty()) cfg.projectionName = "orthogonal";
		if (cfg.algoName != "random") throw ConfigError("spherical requires --algo random");
		if (cfg.borderPolicyName != "default") throw ConfigError("spherical requires --borderPolicy default");
		if (cfg.initialPlacementName != "random") throw ConfigError("spherical requires --initial-placement random");
		if (cfg.projectionName != "orthogonal") throw ConfigError("spherical requires --projection orthogonal");
	} else if (cfg.finalDimension > cfg.dimension) {
		throw ConfigError("final dimension > computation dimension");
	}
	if (cfg.projectionName.empty()) {
		if (cfg.spaceName == "hyperbolic" && cfg.dimension == 2 && cfg.finalDimension == 2) {
			cfg.projectionName = "poincare";
		} else {
			cfg.projectionName = (cfg.dimension > cfg.finalDimension) ? "orthogonal" : "identity";
		}
	}
	if (!hasSeed) {
		cfg.seed = std::chrono::steady_clock::now().time_since_epoch().count();
	}

	if (figSizeArg.empty()) {
		cfg.figSize = std::vector<int32_t>(cfg.finalDimension, kDefaultFaRFigSide);
	} else {
		cfg.figSize = parseFigSize(figSizeArg, cfg.finalDimension);
	}
	if (static_cast<int>(cfg.figSize.size()) != cfg.finalDimension) {
		throw ConfigError("figSize length != final dimension");
	}

	if (!cfg.isValid()) {
		throw ConfigError("Invalid configuration: missing or invalid options");
	}

	return cfg;
}

static AdamSchedule parseAdamSchedule(const std::string& value) {
	if (value == "constant") return AdamSchedule::Constant;
	if (value == "timeDecay") return AdamSchedule::TimeDecay;
	if (value == "cosine") return AdamSchedule::Cosine;
	if (value == "oneCycle") return AdamSchedule::OneCycle;
	throw ConfigError("FaR: unknown --lrSchedule '" + value + "'");
}

// используется в фабрике при создании
FaRInteractiveParams readFaRInteractiveParams(std::istream& in, std::ostream& out) {
	out << "FaR (--C --I --solver --saveEnergy; adam: --lr --lrSchedule --s0 --minRatio --peakFraction; lbfgs: --history --maxLineSearch --gradTol), empty = defaults: " << std::flush;
	std::string line;
	if (!std::getline(in, line)) {
		throw ConfigError("FaR: EOF");
	}

	FaRInteractiveParams params{kDefaultFaRIters, kDefaultFaRC};
	bool hasLBFGSOptions = false;
	bool hasAdamOptions = false, hasS0 = false, hasMinRatio = false, hasPeakFraction = false;

	std::istringstream ls(line);
	std::string flag;
	while (ls >> flag) {
		if (flag == "--saveEnergy") {
			params.saveEnergy = true;
			continue;
		}
		const bool lbfgsOption = flag == "--history" || flag == "--maxLineSearch" || flag == "--gradTol";
		const bool adamOption = flag == "--lr" || flag == "--lrSchedule" || flag == "--s0"
			|| flag == "--minRatio" || flag == "--peakFraction";
		if (!lbfgsOption && !adamOption && flag != "--C" && flag != "--I" && flag != "--solver") {
			throw ConfigError("FaR: unknown option: " + flag);
		}
		std::string val;
		if (!(ls >> std::quoted(val))) {
			throw ConfigError("FaR: value after " + flag);
		}
		if (adamOption) hasAdamOptions = true;
		if (flag == "--lrSchedule") {
			params.adam.schedule = parseAdamSchedule(val);
			continue;
		}
		if (flag == "--solver") {
			if (val != "default" && val != "adam" && val != "lbfgs") {
				throw ConfigError("FaR: unknown solver '" + val + "' (expected default, adam or lbfgs)");
			}
			params.solver = val;
			continue;
		}
		try {
			if (lbfgsOption) {
				hasLBFGSOptions = true;
				size_t parsed = 0;
				if (flag == "--gradTol") {
					auto tol = std::stold(val, &parsed);
					if (tol < 0 || !std::isfinite(tol)) throw ConfigError(flag);
					params.lbfgs.gradTol = tol;
				} else {
					int value = std::stoi(val, &parsed);
					if (value < 1) throw ConfigError(flag);
					if (flag == "--history") params.lbfgs.history = value;
					else params.lbfgs.maxLineSearch = value;
				}
				if (parsed != val.size()) throw ConfigError(flag);
			} else if (adamOption) {
				size_t parsed = 0;
				const auto value = std::stold(val, &parsed);
				if (parsed != val.size() || !std::isfinite(value)) throw ConfigError(flag);
				if (flag == "--minRatio") {
					if (value < 0 || value > 1) throw ConfigError(flag);
					params.adam.minRatio = value;
					hasMinRatio = true;
				} else if (flag == "--peakFraction") {
					if (value <= 0 || value >= 1) throw ConfigError(flag);
					params.adam.peakFraction = value;
					hasPeakFraction = true;
				} else {
					if (value <= 0) throw ConfigError(flag);
					if (flag == "--s0") {
						params.adam.s0 = value;
						hasS0 = true;
					} else params.adam.lr = value;
				}
			} else if (flag == "--C") {
				params.c = std::stold(val);
			} else {
				params.iters = static_cast<int32_t>(std::stol(val));
			}
		} catch (const std::exception&) {
			throw ConfigError("FaR: bad number (" + flag + ")");
		}
	}
	if (hasAdamOptions && params.solver != "adam") throw ConfigError("FaR: Adam options require --solver adam");
	if (hasS0 && params.adam.schedule != AdamSchedule::TimeDecay) throw ConfigError("FaR: --s0 requires timeDecay");
	if (hasMinRatio && params.adam.schedule != AdamSchedule::Cosine && params.adam.schedule != AdamSchedule::OneCycle)
		throw ConfigError("FaR: --minRatio requires cosine or oneCycle");
	if (hasPeakFraction && params.adam.schedule != AdamSchedule::OneCycle) throw ConfigError("FaR: --peakFraction requires oneCycle");
	if (hasLBFGSOptions && params.solver != "lbfgs") throw ConfigError("FaR: L-BFGS options require --solver lbfgs");
	return params;
}

// используется в фабрике при создании
BorderPolicyInteractiveParams readBorderPolicyInteractiveParams(
	const std::string& borderPolicyName,
	int32_t dim,
	std::istream& in,
	std::ostream& out
) {
	out << "BorderPolicy " << borderPolicyName << " params, empty = defaults: " << std::flush;
	std::string line;
	if (!std::getline(in, line)) {
		throw ConfigError("BorderPolicy: EOF");
	}

	BorderPolicyInteractiveParams p;
	if (line.empty()) {
		return p;
	}

	std::istringstream ls(line);
	std::string flag;
	while (ls >> flag) {
		if (borderPolicyName == "default") {
			throw ConfigError("BorderPolicy default: no params expected");
		}
		if (borderPolicyName == "poly") {
			if (flag != "--S") {
				throw ConfigError("BorderPolicy poly: expected --S, got: " + flag);
			}
			std::string val;
			if (!(ls >> std::quoted(val))) { // NOTE: без понятния как это работает
				throw ConfigError("BorderPolicy poly: value after --S");
			}
			p.sideSizes = parseBorderSideSizes(val, dim);
		} else {
			throw ConfigError("BorderPolicy: unknown name: " + borderPolicyName);
		}
	}
	return p;
}

} // namespace gd
