#include "Curve.hpp"

#include <algorithm>
#include <cmath>

namespace TuxClocker {

static int sign(double v) { return (v > 0) - (v < 0); }

// Shape-preserving tangent for the end of a segment, from the three-point formula
static double endTangent(double h0, double h1, double d0, double d1) {
	double m = ((2 * h0 + h1) * d0 - h0 * d1) / (h0 + h1);
	if (sign(m) != sign(d0))
		return 0;
	if (sign(d0) != sign(d1) && std::abs(m) > 3 * std::abs(d0))
		return 3 * d0;
	return m;
}

Curve::Curve(std::vector<CurvePoint> points, Interpolation interp)
    : m_points(std::move(points)), m_interp(interp) {
	if (m_interp != Interpolation::Monotone)
		return;

	auto n = m_points.size();
	std::vector<double> h(n - 1), d(n - 1);
	for (size_t i = 0; i + 1 < n; i++) {
		h[i] = m_points[i + 1].x - m_points[i].x;
		d[i] = (m_points[i + 1].y - m_points[i].y) / h[i];
	}

	m_tangents.resize(n);
	if (n == 2) {
		m_tangents[0] = m_tangents[1] = d[0];
		return;
	}
	for (size_t i = 1; i + 1 < n; i++) {
		if (d[i - 1] * d[i] <= 0) {
			// Local extremum or flat part
			m_tangents[i] = 0;
			continue;
		}
		// Weighted harmonic mean
		double w1 = 2 * h[i] + h[i - 1];
		double w2 = h[i] + 2 * h[i - 1];
		m_tangents[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i]);
	}
	m_tangents[0] = endTangent(h[0], h[1], d[0], d[1]);
	m_tangents[n - 1] = endTangent(h[n - 2], h[n - 3], d[n - 2], d[n - 3]);
}

std::optional<Curve> Curve::create(std::vector<CurvePoint> points, Interpolation interp) {
	if (points.size() < 2)
		return std::nullopt;
	for (auto &p : points)
		if (!std::isfinite(p.x) || !std::isfinite(p.y))
			return std::nullopt;

	std::sort(points.begin(), points.end(),
	    [](const CurvePoint &l, const CurvePoint &r) { return l.x < r.x; });
	for (size_t i = 0; i + 1 < points.size(); i++)
		if (points[i].x == points[i + 1].x)
			return std::nullopt;

	return Curve{std::move(points), interp};
}

double Curve::evaluate(double x) const {
	// Negated so NaN lands here too instead of indexing past the end below
	if (!(x > m_points.front().x))
		return m_points.front().y;
	if (x >= m_points.back().x)
		return m_points.back().y;

	// First point with a greater x; the segment is [i - 1, i]. A reading exactly on
	// an interior point lands on the segment starting from it.
	auto it = std::upper_bound(m_points.begin(), m_points.end(), x,
	    [](double v, const CurvePoint &p) { return v < p.x; });
	size_t i = it - m_points.begin() - 1;
	auto &a = m_points[i];
	auto &b = m_points[i + 1];
	double h = b.x - a.x;
	double t = (x - a.x) / h;

	if (m_interp == Interpolation::Linear)
		return a.y + t * (b.y - a.y);

	// Cubic Hermite
	double t2 = t * t, t3 = t2 * t;
	return (2 * t3 - 3 * t2 + 1) * a.y + (t3 - 2 * t2 + t) * h * m_tangents[i] +
	       (-2 * t3 + 3 * t2) * b.y + (t3 - t2) * h * m_tangents[i + 1];
}

} // namespace TuxClocker
