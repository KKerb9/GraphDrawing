#pragma once

#include <algorithm>
#include <cmath>

namespace gd {

enum class AdamSchedule { Constant, TimeDecay, Cosine, OneCycle };

struct AdamOptions {
	long double lr = 0.001L;
	AdamSchedule schedule = AdamSchedule::Constant;
	long double s0 = 1;
	long double minRatio = 0.1L;
	long double peakFraction = 0.3L;

	// iteration is zero-based. lr is the initial rate, or the peak for OneCycle.
	long double learningRate(int iteration, int iterations) const {
		if (schedule == AdamSchedule::Constant) return lr;
		if (schedule == AdamSchedule::TimeDecay) return lr * std::sqrt(s0 / (s0 + iteration));
		if (iterations <= 1) return lr;

		const int last = iterations - 1;
		int peak = 0;
		if (schedule == AdamSchedule::OneCycle) {
			// With two steps only the rising segment fits.
			peak = last == 1 ? 1 : std::clamp(static_cast<int>(std::lround(peakFraction * last)), 1, last - 1);
			if (iteration < peak) {
				const long double progress = static_cast<long double>(iteration) / peak;
				return lr * (minRatio + (1 - minRatio) * progress);
			}
		}
		if (iteration == peak) return lr;
		const long double progress = static_cast<long double>(iteration - peak) / (last - peak);
		const long double weight = (1 + std::cos(std::acos(-1.0L) * progress)) / 2;
		return lr * (minRatio + (1 - minRatio) * weight);
	}
};

} // namespace gd
