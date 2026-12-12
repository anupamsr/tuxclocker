#pragma once

#include "Adaptors.hpp"
#include <Device.hpp>

#include <memory>
#include <patterns.hpp>
#include <QDebug>
#include <QDBusAbstractAdaptor>

using namespace TuxClocker::Device;
using namespace mpark::patterns;

class AdaptorFactory {
public:
	/* Returns a raw pointer since smart pointers caused some scope issues.
	 * TODO: try to use smart pointers instead? */
	static std::optional<QDBusAbstractAdaptor *> adaptor(
	    QObject *obj, DeviceInterface iface, const QString &path, CurveController &curves) {
		std::optional<QDBusAbstractAdaptor *> retval = std::nullopt;
		match(iface)(
		    pattern(as<StaticReadable>(arg)) =
			[&](auto sr) { retval = new StaticReadableAdaptor(obj, sr); },
		    pattern(as<DynamicReadable>(arg)) =
			[&](auto dr) {
				curves.registerReadable(path, dr);
				retval = new DynamicReadableAdaptor(obj, dr);
			},
		    pattern(as<Assignable>(arg)) =
			[&](auto a) {
				curves.registerAssignable(path, a);
				retval = new AssignableAdaptor(obj, a, path, curves);
			},
		    pattern(_) = [] {});
		return retval;
	}
};
