#include "DynamicReadableConnectionData.hpp"

#include <QDataStream>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

enum RangeType {
	IntRange,
	DoubleRange
};

QDataStream &operator<<(QDataStream &out, const TuxClocker::Device::RangeInfo &info) {
	if (std::holds_alternative<TuxClocker::Device::Range<int>>(info)) {
		auto intRange = std::get<TuxClocker::Device::Range<int>>(info);
		out << IntRange << intRange.max << intRange.min;
		return out;
	}

	if (std::holds_alternative<TuxClocker::Device::Range<double>>(info)) {
		auto doubleRange = std::get<TuxClocker::Device::Range<double>>(info);
		out << DoubleRange << doubleRange.max << doubleRange.min;
		return out;
	}
	return out;
}

QDataStream &operator>>(QDataStream &in, TuxClocker::Device::RangeInfo &info) {
	RangeType type;
	in >> type;
	if (type == IntRange) {
		TuxClocker::Device::Range<int> intRange;
		in >> intRange.max >> intRange.min;
		return in;
	}

	if (type == DoubleRange) {
		TuxClocker::Device::Range<double> doubleRange;
		in >> doubleRange.max >> doubleRange.min;
		return in;
	}
	return in;
}

QDataStream &operator<<(QDataStream &out, const DynamicReadableConnectionData &data) {
	out << data.dynamicReadablePath << data.points << data.rangeInfo;
	return out;
}
QDataStream &operator>>(QDataStream &in, DynamicReadableConnectionData &data) {
	in >> data.dynamicReadablePath >> data.points >> data.rangeInfo;
	return in;
}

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
