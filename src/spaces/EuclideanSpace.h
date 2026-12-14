#pragma once

#include "Space.h"

namespace gd {

class EuclideanSpace : public Space {
public:
        explicit EuclideanSpace(int32_t dim);

        std::string name() const override;

        int32_t dimension() const noexcept override;

	bool hasCartesianFrame() const override { return true; }

	bool hasEuclideanCoordinates() const override { return true; }
        Pt cubicDistanceHessian(const Pt&, const Pt&, const Pt&) const override;
        ld dist(const Pt& a, const Pt& b) const override;

        ld norm(const Pt& vec) const override;

        Pt logMap(const Pt& from, const Pt& to) const override;

        Pt expMap(const Pt& from, const Pt& tangent) const override;

        Pt transport(const Pt& from, const Pt& to, const Pt& tangent) const override;

	ld tangentProd(
		const Pt& at,
		const Pt& u,
		const Pt& v
	) const override;

        ld tangentNorm(const Pt& at, const Pt& tangent) const override;

        Pt normalizePoint(const Pt& p, const std::vector<int32_t>& figSize) const override;

        ld volume(const std::vector<int32_t>& figSize) const override;

        bool areGeodesicSegmentsCrossing(const Pt& a, const Pt& b, const Pt& c, const Pt& d) const override;

        bool isValid(const Pt& c) const override;

private:
        int32_t _dim;
        std::string _name;
};

} // namespace gd
