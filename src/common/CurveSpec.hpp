#pragma once

#include "Curve.hpp"

#include <optional>
#include <QJsonObject>
#include <QString>
#include <vector>

namespace TuxClocker {

// What defines a curve-controlled assignable: the readable feeding the curve, the
// curve itself and how readings are filtered. Stored as JSON in profiles.
struct CurveSpec {
	// DBus path of the DynamicReadable
	QString inputPath;
	std::vector<CurvePoint> points;
	Interpolation interpolation = Interpolation::Linear;
	// In the unit of the input: output isn't lowered until the input has fallen this
	// far below the reading that set it
	double hysteresis = 2.0;

	QJsonObject toJson() const;
	// Also reads the pre-1.7 config form (no interpolation/hysteresis, with a
	// "range" key that is ignored)
	static std::optional<CurveSpec> fromJson(const QJsonObject &);
	static std::optional<CurveSpec> fromJson(const QString &);
	QString toJsonString() const;

	// Empty if the points aren't a valid curve
	std::optional<Curve> curve() const { return Curve::create(points, interpolation); }
};

} // namespace TuxClocker
