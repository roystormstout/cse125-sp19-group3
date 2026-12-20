#pragma once

#include "../networking/KillStreak/CoreTypes.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <vector>

// One-unit XZ grid. Visibility tests use the same expanded solids as the grid.
class ArenaNavigation {
	struct Box { glm::vec2 low, high; };
	std::vector<Box> solids;
	glm::ivec2 low{0}, high{0};
	int width = 0;
	std::vector<bool> open;

	Point point(int id) const {
		return Point(low.x + id % width, 0, low.y + id / width);
	}

	bool clear(Point from, Point to) const {
		const glm::vec2 start(from.x, from.z), delta(to.x-from.x, to.z-from.z);
		for (const auto& box : solids) {
			float enter = 0, exit = 1;
			for (int axis = 0; axis < 2; ++axis) {
				if (std::abs(delta[axis]) < 0.00001f) {
					if (start[axis] < box.low[axis] || start[axis] > box.high[axis]) exit = -1;
				} else {
					float a = (box.low[axis]-start[axis])/delta[axis];
					float b = (box.high[axis]-start[axis])/delta[axis];
					enter = std::max(enter, std::min(a,b));
					exit = std::min(exit, std::max(a,b));
				}
				if (enter > exit) break;
			}
			if (enter <= exit) return false;
		}
		return true;
	}

public:
	void addObstacle(Point center, Point size, float radius, bool perimeter) {
		const float dy = std::max(0.0f, std::abs(center.y) - size.y * 0.5f);
		if (dy >= radius) return;
		const glm::vec2 pos(center.x, center.z);
		const auto half = glm::vec2(size.x, size.z) * 0.5f + std::sqrt(radius*radius - dy*dy) + 0.05f;
		solids.push_back({pos-half, pos+half});
		if (perimeter) {
			low = glm::min(low, glm::ivec2(glm::ceil(pos)));
			high = glm::max(high, glm::ivec2(glm::floor(pos)));
		}
	}

	void build() {
		width = high.x - low.x + 1;
		open.resize(width * (high.y-low.y+1));
		for (int i = 0; i < open.size(); ++i) open[i] = clear(point(i), point(i));
	}

	bool walkable(Point position, float margin = 0) const {
		if (position.x < low.x + margin || position.x > high.x - margin ||
			position.z < low.y + margin || position.z > high.y - margin) return false;
		const glm::vec2 p(position.x, position.z);
		for (const auto& box : solids) {
			if (p.x >= box.low.x - margin && p.x <= box.high.x + margin &&
				p.y >= box.low.y - margin && p.y <= box.high.y + margin) return false;
		}
		return true;
	}

	// Return a stack, with the next turn at the back and the accepted goal at the front.
	std::vector<Point> route(Point start, Point goal) const {
		goal.x = glm::clamp(goal.x, float(low.x), float(high.x));
		goal.z = glm::clamp(goal.z, float(low.y), float(high.y));
		goal.y = 0;
		if (clear(start, goal)) return {goal};

		using Candidate = std::pair<float, int>;
		std::priority_queue<Candidate, std::vector<Candidate>, std::greater<Candidate>> frontier;
		std::vector<float> cost(open.size(), std::numeric_limits<float>::infinity());
		std::vector<int> parent(open.size(), -1);
		std::vector<bool> visited(open.size(), false);
		int source = -1, target = -1;
		float first = std::numeric_limits<float>::infinity(), last = first;
		for (int i = 0; i < open.size(); ++i) {
			if (!open[i]) continue;
			const auto p = point(i);
			const float a = glm::distance(start, p), b = glm::distance(goal, p);
			if (a < first && a < 2.5f && clear(start, p)) { first = a; source = i; }
			if (b < last) { last = b; target = i; }
		}
		if (source < 0) return {};
		int nearest = source;
		cost[source] = 0;
		frontier.push({0.0f, source});
		while (!frontier.empty()) {
			const auto current = frontier.top();
			frontier.pop();
			const int id = current.second;
			if (visited[id]) continue;
			visited[id] = true;
			if (glm::distance(point(id), goal) < glm::distance(point(nearest), goal)) nearest = id;
			if (id == target) { nearest = id; break; }
			for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
				const int x = id % width + dx, next = id + dy * width + dx;
				if (x < 0 || x >= width || next < 0 || next >= open.size() || !open[next] || visited[next]) continue;
				if (dx && dy && (!open[id+dx] || !open[id+dy*width])) continue;
				const float tentative = cost[id] + (dx && dy ? 1.414214f : 1.0f);
				if (tentative >= cost[next]) continue;
				cost[next] = tentative;
				parent[next] = id;
				frontier.push({tentative + glm::distance(point(next), point(target)), next});
			}
		}

		std::vector<Point> turns;
		Point anchor = point(nearest);
		if (clear(anchor, goal)) anchor = goal;
		turns.push_back(anchor);
		for (int id = nearest; parent[id] != -1; id = parent[id]) {
			if (!clear(anchor, point(parent[id]))) {
				anchor = point(id);
				turns.push_back(anchor);
			}
		}
		if (!clear(start, anchor)) turns.push_back(point(source));
		return turns;
	}
};
