// A growing packing of equal metric balls. Existing centers never move.
// Vantage-point partitions prune nearest-neighbor queries using the triangle inequality.
#pragma once
#include "../spaces/Space.h"
#include <limits>

namespace gd {
class MetricBallSites {
	struct Node {
		std::vector<size_t> ids;
		size_t pivot = 0;
		ld split = 0;
		std::unique_ptr<Node> near, far;
	};
	const Space& space;
	Node root;
	std::vector<Pt> centers;

	void insert(Node& node, size_t id) {
		if (node.near) {
			insert(space.dist(centers[node.pivot], centers[id]) < node.split ? *node.near : *node.far, id);
			return;
		}
		node.ids.push_back(id);
		if (node.ids.size() < 32) return;
		node.pivot = node.ids.back();
		node.ids.pop_back();
		std::vector<ld> distances;
		for (auto j : node.ids) distances.push_back(space.dist(centers[node.pivot], centers[j]));
		auto ordered = distances;
		auto mid = ordered.begin() + ordered.size() / 2;
		std::nth_element(ordered.begin(), mid, ordered.end());
		node.split = *mid;
		node.near = std::make_unique<Node>();
		node.far = std::make_unique<Node>();
		for (size_t i = 0; i < distances.size(); ++i)
			(distances[i] < node.split ? node.near : node.far)->ids.push_back(node.ids[i]);
		node.ids.clear();
	}
	void search(const Node& node, const Pt& p, size_t& best, ld& distance) const {
		auto visit = [&](size_t i) {
			ld d = space.dist(centers[i], p);
			if (d < distance) { best = i; distance = d; }
			return d;
		};
		if (!node.near) {
			for (auto i : node.ids) visit(i);
			return;
		}
		const ld delta = visit(node.pivot) - node.split;
		const bool near = delta < 0;
		search(near ? *node.near : *node.far, p, best, distance);
		if (std::abs(delta) <= distance + 1e-10L)
			search(near ? *node.far : *node.near, p, best, distance);
	}
public:
	explicit MetricBallSites(const Space& s) : space(s) {}
	const Pt& operator[](size_t i) const { return centers[i]; }
	size_t size() const { return centers.size(); }
	std::pair<size_t, ld> nearest(const Pt& p) const {
		size_t id = 0;
		ld distance = std::numeric_limits<ld>::infinity();
		search(root, p, id, distance);
		return {id, distance};
	}
	size_t snap(const Pt& p, ld diameter) {
		auto [id, distance] = nearest(p);
		if (distance < diameter * (1 - 1e-9L)) return id;
		id = centers.size();
		centers.push_back(p);
		insert(root, id);
		return id;
	}
};
} // namespace gd
