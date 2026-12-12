#pragma once

#include <optional>
#include <utility>
#include <vector>

namespace TuxClocker {

enum class Interpolation {
	Linear,
	// Monotone cubic (Fritsch-Carlson). Smooth, but never overshoots the points
	Monotone
};

struct CurvePoint {
	double x, y;
};

// y = f(x) through a set of points. Outside the points the value is clamped to
// the first/last point's y.
class Curve {
public:
	// Fails with fewer than two points, non-finite values or duplicate x values.
	// The points don't need to be sorted.
	static std::optional<Curve> create(std::vector<CurvePoint> points, Interpolation interp);

	double evaluate(double x) const;
	const std::vector<CurvePoint> &points() const { return m_points; }
	Interpolation interpolation() const { return m_interp; }
private:
	Curve(std::vector<CurvePoint> points, Interpolation interp);

	std::vector<CurvePoint> m_points; // Sorted by x
	std::vector<double> m_tangents;	  // Only used by Monotone
	Interpolation m_interp;
};

} // namespace TuxClocker
