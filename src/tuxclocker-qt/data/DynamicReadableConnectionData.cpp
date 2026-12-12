#include "DynamicReadableConnectionData.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

QString DynamicReadableConnectionData::toJson() const {
	QJsonArray pointArr;
	for (auto &p : points)
		pointArr.append(QJsonArray{p.x(), p.y()});

	QJsonObject range;
	if (std::holds_alternative<TuxClocker::Device::Range<int>>(rangeInfo)) {
		auto r = std::get<TuxClocker::Device::Range<int>>(rangeInfo);
		range = {{"type", "int"}, {"min", r.min}, {"max", r.max}};
	} else {
		auto r = std::get<TuxClocker::Device::Range<double>>(rangeInfo);
		range = {{"type", "double"}, {"min", r.min}, {"max", r.max}};
	}

	QJsonObject obj{
	    {"path", dynamicReadablePath},
	    {"range", range},
	    {"points", pointArr},
	};
	return QString::fromUtf8(QJsonDocument{obj}.toJson(QJsonDocument::Compact));
}

std::optional<DynamicReadableConnectionData> DynamicReadableConnectionData::fromJson(
    const QString &str) {
	// The config is meant to be hand-editable: reject anything malformed
	// instead of silently applying a broken curve
	auto doc = QJsonDocument::fromJson(str.toUtf8());
	if (!doc.isObject())
		return std::nullopt;

	auto obj = doc.object();
	DynamicReadableConnectionData data;

	auto path = obj["path"];
	if (!path.isString() || path.toString().isEmpty())
		return std::nullopt;
	data.dynamicReadablePath = path.toString();

	auto points = obj["points"];
	if (!points.isArray() || points.toArray().size() < 2)
		return std::nullopt;
	for (auto p : points.toArray()) {
		auto xy = p.toArray();
		if (xy.size() != 2 || !xy[0].isDouble() || !xy[1].isDouble())
			return std::nullopt;
		data.points.append(QPointF{xy[0].toDouble(), xy[1].toDouble()});
	}

	auto range = obj["range"].toObject();
	auto type = range["type"].toString();
	auto min = range["min"], max = range["max"];
	if (!min.isDouble() || !max.isDouble())
		return std::nullopt;
	if (type == "int")
		data.rangeInfo = TuxClocker::Device::Range<int>{min.toInt(), max.toInt()};
	else if (type == "double")
		data.rangeInfo = TuxClocker::Device::Range<double>{min.toDouble(), max.toDouble()};
	else
		return std::nullopt;

	return data;
}

// Comparing just the path should be enough for our purposes
bool operator==(
    const DynamicReadableConnectionData &lhs, const DynamicReadableConnectionData &rhs) {
	return lhs.dynamicReadablePath == rhs.dynamicReadablePath;
}
