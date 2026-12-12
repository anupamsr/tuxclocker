#include "CurveSpec.hpp"

#include <cmath>
#include <QJsonArray>
#include <QJsonDocument>

namespace TuxClocker {

QJsonObject CurveSpec::toJson() const {
	QJsonArray pointArr;
	for (auto &p : points)
		pointArr.append(QJsonArray{p.x, p.y});

	return {
	    {"input", inputPath},
	    {"interpolation", interpolation == Interpolation::Monotone ? "monotone" : "linear"},
	    {"hysteresis", hysteresis},
	    {"points", pointArr},
	};
}

QString CurveSpec::toJsonString() const {
	return QString::fromUtf8(QJsonDocument{toJson()}.toJson(QJsonDocument::Compact));
}

std::optional<CurveSpec> CurveSpec::fromJson(const QJsonObject &obj) {
	// The config is meant to be hand-editable: reject anything malformed
	// instead of silently applying a broken curve
	CurveSpec spec;

	// "path" is the pre-1.7 name
	auto input = obj.contains("input") ? obj["input"] : obj["path"];
	if (!input.isString() || input.toString().isEmpty())
		return std::nullopt;
	spec.inputPath = input.toString();

	auto points = obj["points"];
	if (!points.isArray())
		return std::nullopt;
	for (auto p : points.toArray()) {
		auto xy = p.toArray();
		if (xy.size() != 2 || !xy[0].isDouble() || !xy[1].isDouble())
			return std::nullopt;
		spec.points.push_back({xy[0].toDouble(), xy[1].toDouble()});
	}

	if (obj.contains("interpolation")) {
		auto interp = obj["interpolation"].toString();
		if (interp == "linear")
			spec.interpolation = Interpolation::Linear;
		else if (interp == "monotone")
			spec.interpolation = Interpolation::Monotone;
		else
			return std::nullopt;
	}

	if (obj.contains("hysteresis")) {
		auto h = obj["hysteresis"];
		if (!h.isDouble() || h.toDouble() < 0 || !std::isfinite(h.toDouble()))
			return std::nullopt;
		spec.hysteresis = h.toDouble();
	}

	if (!spec.curve().has_value())
		return std::nullopt;
	return spec;
}

std::optional<CurveSpec> CurveSpec::fromJson(const QString &str) {
	auto doc = QJsonDocument::fromJson(str.toUtf8());
	if (!doc.isObject())
		return std::nullopt;
	return fromJson(doc.object());
}

} // namespace TuxClocker
