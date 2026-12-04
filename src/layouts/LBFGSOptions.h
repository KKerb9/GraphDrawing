#pragma once

#include <cstdint>

namespace gd {

struct LBFGSOptions {
	int32_t history = 10;
	int32_t maxLineSearch = 20;
	long double gradTol = 1e-6L;
};

} // namespace gd
