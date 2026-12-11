#include "src/gameplay/navigation/NavGrid.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <queue>

namespace game::nav {

void NavGrid::Build(const NavMap& map, const GridConfig& config)
{
	m_cfg = config;
	m_origin = map.boundsMin;
	m_w = std::max(1, static_cast<int>(std::ceil((map.boundsMax.x - map.boundsMin.x) / config.cell)));
	m_h = std::max(1, static_cast<int>(std::ceil((map.boundsMax.y - map.boundsMin.y) / config.cell)));
	m_blocked.assign(static_cast<size_t>(m_w) * static_cast<size_t>(m_h), 0);
	for (const Rect& r : map.rects) {
		const float reach = glm::length(r.half) + config.agentRadius + config.cell;
		const glm::ivec2 lo = ToCell(r.center - glm::vec2(reach)), hi = ToCell(r.center + glm::vec2(reach));
		for (int y = std::max(0, lo.y); y <= std::min(m_h - 1, hi.y); ++y)
			for (int x = std::max(0, lo.x); x <= std::min(m_w - 1, hi.x); ++x)
				if (RectDistance(r, ToWorld({ x, y }), config.agentRadius) <= 0.0f) m_blocked[Index(x, y)] = 1;
	}
}

glm::ivec2 NavGrid::ToCell(const glm::vec2& p) const
{
	return { static_cast<int>(std::floor((p.x - m_origin.x) / m_cfg.cell)), static_cast<int>(std::floor((p.y - m_origin.y) / m_cfg.cell)) };
}

glm::vec2 NavGrid::ToWorld(const glm::ivec2& c) const
{
	return m_origin + (glm::vec2(c) + 0.5f) * m_cfg.cell;
}

bool NavGrid::Walkable(const glm::vec2& p) const
{
	const glm::ivec2 c = ToCell(p);
	return WalkableCell(c.x, c.y);
}

bool NavGrid::Snap(const glm::vec2& p, float maxRadius, glm::vec2& out) const
{
	const glm::ivec2 c = ToCell(p);
	const int rings = static_cast<int>(std::ceil(maxRadius / m_cfg.cell));
	float best = std::numeric_limits<float>::max();
	bool found = false;
	for (int dy = -rings; dy <= rings; ++dy)
		for (int dx = -rings; dx <= rings; ++dx) {
			if (!WalkableCell(c.x + dx, c.y + dy)) continue;
			const glm::vec2 w = ToWorld({ c.x + dx, c.y + dy });
			const float d = glm::length(w - p);
			if (d <= maxRadius && d < best) { best = d; out = w; found = true; }
		}
	return found;
}

bool NavGrid::LineWalkable(const glm::vec2& a, const glm::vec2& b) const
{
	const float length = glm::length(b - a);
	const int steps = std::max(1, static_cast<int>(std::ceil(length / (m_cfg.cell * 0.5f))));
	for (int i = 0; i <= steps; ++i)
		if (!Walkable(a + (b - a) * (static_cast<float>(i) / static_cast<float>(steps)))) return false;
	return true;
}

int NavGrid::CountWalkable() const
{
	return static_cast<int>(std::count(m_blocked.begin(), m_blocked.end(), std::uint8_t(0)));
}

float PathLength(const std::vector<glm::vec2>& path)
{
	float total = 0.0f;
	for (size_t i = 1; i < path.size(); ++i) total += glm::length(path[i] - path[i - 1]);
	return total;
}

std::vector<glm::vec2> NavGrid::FindPath(const glm::vec2& from, const glm::vec2& to,
	const std::vector<glm::vec2>& plugs, float plugRadius) const
{
	glm::vec2 start, goal = to;
	// Salida: el jugador siempre esta en un sitio fisicamente libre, pero puede caer en una celda engordada.
	// Destino: un objeto (tablero, mancha...) suele estar dentro de su propio obstaculo; vale cualquier celda libre
	// a menos de kGoalRadius de el. Si el destino ya es transitable se va exactamente a el.
	constexpr float kGoalRadius = 2.4f;
	if (!Valid() || !Snap(from, 1.5f, start)) return {};
	const bool exactGoal = Snap(to, 0.2f, goal);
	const glm::ivec2 s = ToCell(start);
	glm::ivec2 g = ToCell(goal);
	const auto atGoal = [&](int x, int y) {
		if (exactGoal) return x == g.x && y == g.y;
		return WalkableCell(x, y) && glm::length(ToWorld({ x, y }) - to) <= kGoalRadius;
	};
	std::vector<std::uint8_t> plugged;
	if (!plugs.empty()) {
		plugged.assign(m_blocked.size(), 0);
		for (const glm::vec2& p : plugs) {
			const int rr = static_cast<int>(std::ceil(plugRadius / m_cfg.cell));
			const glm::ivec2 c = ToCell(p);
			for (int dy = -rr; dy <= rr; ++dy)
				for (int dx = -rr; dx <= rr; ++dx)
					if (dx * dx + dy * dy <= rr * rr && c.x + dx >= 0 && c.y + dy >= 0 && c.x + dx < m_w && c.y + dy < m_h)
						plugged[Index(c.x + dx, c.y + dy)] = 1;
		}
		if (plugged[Index(s.x, s.y)]) return {};
	}
	const auto open = [&](int x, int y) { return WalkableCell(x, y) && (plugged.empty() || !plugged[Index(x, y)]); };

	const size_t count = m_blocked.size();
	std::vector<float> cost(count, std::numeric_limits<float>::max());
	std::vector<int> parent(count, -1);
	using Item = std::pair<float, int>;
	std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
	const auto heuristic = [&](int x, int y) {
		if (!exactGoal) return std::max(0.0f, glm::length(ToWorld({ x, y }) - to) - kGoalRadius) / m_cfg.cell;
		const float dx = static_cast<float>(std::abs(x - g.x)), dy = static_cast<float>(std::abs(y - g.y));
		return (dx + dy) + (1.41421356f - 2.0f) * std::min(dx, dy);
	};
	cost[Index(s.x, s.y)] = 0.0f;
	queue.push({ heuristic(s.x, s.y), static_cast<int>(Index(s.x, s.y)) });
	static const int dxs[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, dys[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	bool reached = false;
	while (!queue.empty()) {
		const int cur = queue.top().second;
		const float f = queue.top().first;
		queue.pop();
		const int cx = cur % m_w, cy = cur / m_w;
		if (f > cost[static_cast<size_t>(cur)] + heuristic(cx, cy) + 1.0e-3f) continue;
		if (atGoal(cx, cy)) { reached = true; g = { cx, cy }; break; }
		for (int k = 0; k < 8; ++k) {
			const int nx = cx + dxs[k], ny = cy + dys[k];
			if (!open(nx, ny)) continue;
			if (k >= 4 && (!open(cx + dxs[k], cy) || !open(cx, cy + dys[k]))) continue;   // sin cortar esquinas
			const float step = k >= 4 ? 1.41421356f : 1.0f;
			const size_t ni = Index(nx, ny);
			const float next = cost[static_cast<size_t>(cur)] + step;
			if (next < cost[ni]) {
				cost[ni] = next;
				parent[ni] = cur;
				queue.push({ next + heuristic(nx, ny), static_cast<int>(ni) });
			}
		}
	}
	if (!reached) return {};
	std::vector<glm::vec2> raw;
	for (int cur = static_cast<int>(Index(g.x, g.y)); cur != -1; cur = parent[static_cast<size_t>(cur)])
		raw.push_back(ToWorld({ cur % m_w, cur / m_w }));
	std::reverse(raw.begin(), raw.end());
	raw.front() = from == start ? from : start;
	// Simplificacion: se salta a la celda mas lejana con linea recta libre (y sin cruzar un tapon).
	const auto clear = [&](const glm::vec2& a, const glm::vec2& b) {
		if (!LineWalkable(a, b)) return false;
		for (const glm::vec2& p : plugs) {
			const glm::vec2 ab = b - a;
			const float t = std::clamp(glm::dot(p - a, ab) / std::max(1.0e-6f, glm::dot(ab, ab)), 0.0f, 1.0f);
			if (glm::length(a + ab * t - p) < plugRadius) return false;
		}
		return true;
	};
	std::vector<glm::vec2> path{ raw.front() };
	size_t i = 0;
	while (i + 1 < raw.size()) {
		size_t j = raw.size() - 1;
		while (j > i + 1 && !clear(raw[i], raw[j])) --j;
		path.push_back(raw[j]);
		i = j;
	}
	return path;
}

} // namespace game::nav
