#pragma once

#include <Device.hpp>
#include <QMetaType>
#include <QPointF>
#include <optional>
#include <QString>
#include <QVector>

struct DynamicReadableConnectionData {
	// y = f(x)
	QVector<QPointF> points;
	// DBus path
	QString dynamicReadablePath;
	TuxClocker::Device::RangeInfo rangeInfo;

	// Human-readable (JSON) representation for config files
	QString toJson() const;
	static std::optional<DynamicReadableConnectionData> fromJson(const QString &);

	friend bool operator==(
	    const DynamicReadableConnectionData &, const DynamicReadableConnectionData &);
};
Q_DECLARE_METATYPE(DynamicReadableConnectionData);
