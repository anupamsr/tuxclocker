#pragma once

#include "CurveController.hpp"
#include "ProfileManager.hpp"
#include <DBusTypes.hpp>
#include <Device.hpp>
#include <Tree.hpp>
#include <functional>

#include <patterns.hpp>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusArgument>
#include <QDBusVariant>
#include <QDBusMetaType>
#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>

using namespace TuxClocker::Device;
using namespace TuxClocker;
using namespace mpark::patterns;

namespace TCDBus = TuxClocker::DBus;

Q_DECLARE_METATYPE(TCDBus::Result<QDBusVariant>)
Q_DECLARE_METATYPE(TCDBus::Result<QString>)


/* Slots that change something run their action only after polkit has agreed. The
 * reply is sent later, so the value the slot returns is ignored.
 * The adaptor has to derive from QDBusContext itself (not through a helper class):
 * Qt finds the context with qt_metacast("QDBusContext"), and moc only knows about direct
 * bases. Without that, message() and setDelayedReply() would use a null context. */
template <typename R>
R authorizedCall(ProfileManager &profiles, QDBusContext &ctx, const QDBusMessage &msg,
    const QDBusConnection &conn, std::function<void()> delayReply, std::function<R()> action,
    R placeholder) {
	auto auth = profiles.authorizer();
	if (!auth)
		return action();
	Q_UNUSED(ctx);
	delayReply();
	auth->check(msg.service(), [=](bool ok) {
		conn.send(ok ? msg.createReply(QVariant::fromValue(action()))
			     : msg.createErrorReply("org.tuxclocker.Error.NotAuthorized",
				   "Not authorized to change settings"));
	});
	return placeholder;
}

#define TC_AUTHORIZED_MEMBER \
	template <typename R> \
	R authorized(ProfileManager &profiles, std::function<R()> action, R placeholder) { \
		return authorizedCall<R>(profiles, *this, message(), connection(), \
		    [this] { setDelayedReply(true); }, action, placeholder); \
	}

/* On success, returns the value, on error 'error' field is set and the error
   code is stored in 'value' */
class DynamicReadableAdaptor : public QDBusAbstractAdaptor {
public:
	explicit DynamicReadableAdaptor(QObject *obj, DynamicReadable dr)
	    : QDBusAbstractAdaptor(obj) {
		// Ideally this should be moved somewhere else but QMetaType does not handle
		// namespaces well
		qDBusRegisterMetaType<TCDBus::Result<QDBusVariant>>();
		qDBusRegisterMetaType<TCDBus::Result<QString>>();
		m_dynamicReadable = dr;
	}
	// Might not have a unit
	TCDBus::Result<QString> unit_() {
		return (m_dynamicReadable.unit().has_value())
			   ? TCDBus::Result<QString>{false,
				 QString::fromStdString(m_dynamicReadable.unit().value())}
			   : TCDBus::Result<QString>{true, QString("")};
	}
public Q_SLOTS:
	TCDBus::Result<QDBusVariant> value() {
		QVariant v;
		TCDBus::Result<QDBusVariant> res{.error = false};
		/* We have to unwrap the value here, another option would be to convert the
		 * std::variant to char*, but that comes with its own issues */
		match(m_dynamicReadable.read())(
		    pattern(as<ReadableValue>(arg)) =
			[&](auto val) {
				match(val)(
				    pattern(as<uint>(arg)) = [&](auto u) { v.setValue(u); },
				    pattern(as<double>(arg)) = [&](auto d) { v.setValue(d); });
			},
		    pattern(as<ReadError>(arg)) =
			[&](auto err) {
				v.setValue(static_cast<int>(err));
				res.error = true;
			});
		res.value = QDBusVariant(v);
		return res;
	}
private:
	Q_OBJECT
	Q_CLASSINFO("D-Bus Interface", "org.tuxclocker.DynamicReadable")
	Q_PROPERTY(TCDBus::Result<QString> unit READ unit_)

	DynamicReadable m_dynamicReadable;
};

Q_DECLARE_METATYPE(TCDBus::Range)
Q_DECLARE_METATYPE(TCDBus::Enumeration)
Q_DECLARE_METATYPE(TCDBus::Result<int>)
Q_DECLARE_METATYPE(TCDBus::Result<double>)
Q_DECLARE_METATYPE(TCDBus::Result<uint>)

class AssignableAdaptor : public QDBusAbstractAdaptor, protected QDBusContext {
public:
	TC_AUTHORIZED_MEMBER
	explicit AssignableAdaptor(
	    QObject *obj, Assignable a, const QString &path, ProfileManager &profiles)
	    : QDBusAbstractAdaptor(obj), m_assignable(a), m_path(path), m_profiles(profiles),
	      m_curves(profiles.curves()) {
		qDBusRegisterMetaType<TCDBus::Range>();
		qDBusRegisterMetaType<TCDBus::Enumeration>();
		qDBusRegisterMetaType<QVector<TCDBus::Enumeration>>();
		qDBusRegisterMetaType<TCDBus::Result<int>>();
		qDBusRegisterMetaType<TCDBus::Result<double>>();
		qDBusRegisterMetaType<TCDBus::Result<uint>>();
		qDBusRegisterMetaType<TCDBus::Result<QString>>();
		qDBusRegisterMetaType<TCDBus::Result<QDBusVariant>>();

		QVariant a_info;
		// Unwrap AssignableInfo :(
		match(a.assignableInfo())(
		    pattern(as<RangeInfo>(arg)) =
			[&](auto r_info) {
				match(r_info)(
				    pattern(as<Range<double>>(arg)) =
					[&](auto dr) {
						TCDBus::Range r{
						    .min = QDBusVariant(QVariant(dr.min)),
						    .max = QDBusVariant(QVariant(dr.max))};
						a_info.setValue(r);
					},
				    pattern(as<Range<int>>(arg)) =
					[&](auto ir) {
						TCDBus::Range r{
						    .min = QDBusVariant(QVariant(ir.min)),
						    .max = QDBusVariant(QVariant(ir.max))};
						a_info.setValue(r);
					});
			},
		    pattern(as<EnumerationVec>(arg)) =
			[&](auto enums) {
				QVector<TCDBus::Enumeration> entries;
				for (const auto &e : enums)
					entries.append({e.key, QString::fromStdString(e.name)});
				a_info.setValue(entries);
			});

		m_dbusAssignableInfo = QDBusVariant(a_info);

		connect(&m_curves, &CurveController::stateChanged, this,
		    [this](const QString &path, const QString &state, const QString &message) {
			    if (path == m_path)
				    emit curveStateChanged(state, message);
		    });
	}
	// JSON of the running curve, empty if there's none
	QString curve_() {
		auto spec = m_curves.curve(m_path);
		return spec.has_value() ? spec->toJsonString() : QString{};
	}
	QDBusVariant assignableInfo_() { return m_dbusAssignableInfo; }
	TCDBus::Result<QString> unit_() {
		if (m_assignable.unit().has_value()) {
			return TCDBus::Result<QString>{.error = false,
			    .value = QString::fromStdString(m_assignable.unit().value())};
		}
		return TCDBus::Result<QString>{.error = true, .value = QString("")};
	}
public Q_SLOTS:
	TCDBus::Result<QDBusVariant> currentValue() {
		// Indicate error by default
		TCDBus::Result<QDBusVariant> retval{
		    .error = true, .value = QDBusVariant(QVariant(0))};
		match(m_assignable.currentValue())(
		    pattern(some(arg)) =
			[&](auto aa) {
				retval.error = false;
				match(aa)(
				    pattern(as<double>(arg)) =
					[&](auto d) { retval.value = QDBusVariant(QVariant(d)); },
				    pattern(as<int>(arg)) =
					[&](auto i) { retval.value = QDBusVariant(QVariant(i)); },
				    pattern(as<uint>(arg)) =
					[&](auto u) { retval.value = QDBusVariant(QVariant(u)); });
			},
		    pattern(none) = [] {});
		return retval;
	}
	// Takes a CurveSpec as JSON
	TCDBus::Result<int> setCurve(QString json) {
		auto spec = TuxClocker::CurveSpec::fromJson(json);
		if (!spec.has_value())
			return {true, static_cast<int>(AssignmentError::InvalidArgument)};
		return authorized<TCDBus::Result<int>>(m_profiles,
		    [this, spec = *spec]() -> TCDBus::Result<int> {
			    auto err = m_profiles.setCurve(m_path, spec);
			    if (err.has_value())
				    return {true, static_cast<int>(*err)};
			    return {false, 0};
		    },
		    {false, 0});
	}
	// Stops the curve, returns to the factory value (or automatic control) and
	// removes the setting from the active profile
	TCDBus::Result<int> resetToDefault() {
		return authorized<TCDBus::Result<int>>(m_profiles,
		    [this]() -> TCDBus::Result<int> {
			    auto err = m_profiles.resetToDefault(m_path);
			    if (err.has_value())
				    return {true, static_cast<int>(*err)};
			    return {false, 0};
		    },
		    {false, 0});
	}
	TCDBus::Result<int> assign(QDBusVariant arg_) {
		return authorized<TCDBus::Result<int>>(
		    m_profiles, [this, v = arg_.variant()] { return doAssign(v); }, {false, 0});
	}
private:
	TCDBus::Result<int> doAssign(const QVariant &v) {
		std::optional<AssignmentError> retval;

		match(m_assignable.assignableInfo())(
		    pattern(as<RangeInfo>(arg)) =
			[&](auto ri) {
				match(ri)(
				    pattern(as<Range<double>>(_)) =
					[&] { retval = m_profiles.assign(m_path, v.value<double>()); },
				    pattern(as<Range<int>>(_)) =
					[&] { retval = m_profiles.assign(m_path, v.value<int>()); });
			},
		    pattern(as<EnumerationVec>(_)) =
			[&] { retval = m_profiles.assign(m_path, v.value<uint>()); });

		TCDBus::Result<int> res{.error = false, 0};
		// Check if optional contains error
		if (retval.has_value()) {
			res.error = true;
			res.value = static_cast<int>(retval.value());
		}

		return res;
	}
Q_SIGNALS:
	// state is "running", "failed" or "stopped"
	void curveStateChanged(QString state, QString message);
private:
	Q_OBJECT
	Q_CLASSINFO("D-Bus Interface", "org.tuxclocker.Assignable")
	Q_PROPERTY(QDBusVariant assignableInfo READ assignableInfo_)
	Q_PROPERTY(TCDBus::Result<QString> unit READ unit_)
	Q_PROPERTY(QString curve READ curve_)

	Assignable m_assignable;
	QString m_path;
	ProfileManager &m_profiles;
	CurveController &m_curves;
	QDBusVariant m_dbusAssignableInfo;
};

Q_DECLARE_METATYPE(TCDBus::DeviceNode)
Q_DECLARE_METATYPE(TCDBus::FlatTreeNode<TCDBus::DeviceNode>)

// Holds the name and hash of nodes, even if they don't implement an interface
class NodeAdaptor : public QDBusAbstractAdaptor {
public:
	NodeAdaptor(QObject *obj, DeviceNode devNode)
	    : QDBusAbstractAdaptor(obj), m_devNode(devNode) {}
	QString name_() { return QString::fromStdString(m_devNode.name); }
	QString hash_() { return QString::fromStdString(m_devNode.hash); }
private:
	Q_OBJECT
	Q_CLASSINFO("D-Bus Interface", "org.tuxclocker.Node")
	Q_PROPERTY(QString hash READ hash_)
	Q_PROPERTY(QString name READ name_)

	DeviceNode m_devNode;
};

// Batched access to the device tree and readings
class MainAdaptor : public QDBusAbstractAdaptor {
public:
	using JsonSource = std::function<QJsonObject()>;
	explicit MainAdaptor(QObject *obj, JsonSource tree, JsonSource readings)
	    : QDBusAbstractAdaptor(obj), m_tree(tree), m_readings(readings) {}
public Q_SLOTS:
	// See TreeJson.hpp
	QString deviceTree() { return QString::fromUtf8(QJsonDocument{m_tree()}.toJson(QJsonDocument::Compact)); }
	// Current value of every DynamicReadable, keyed by path
	QString readAll() { return QString::fromUtf8(QJsonDocument{m_readings()}.toJson(QJsonDocument::Compact)); }
private:
	Q_OBJECT
	Q_CLASSINFO("D-Bus Interface", "org.tuxclocker")

	JsonSource m_tree, m_readings;
};

class StaticReadableAdaptor : public QDBusAbstractAdaptor {
public:
	StaticReadableAdaptor(QObject *obj, StaticReadable readable)
	    : QDBusAbstractAdaptor(obj), m_readable(readable) {
		qDBusRegisterMetaType<TCDBus::Result<QString>>();
		// Unwrap the value and store in QDBusVariant
		match(m_readable.value())(pattern(as<uint>(arg)) = [this](auto i) {
			m_value = QDBusVariant(QVariant(i));
		});

		m_unit = (m_readable.unit().has_value())
			     ? TCDBus::Result<QString>{false,
				   QString::fromStdString(m_readable.unit().value())}
			     : TCDBus::Result<QString>{true, ""};
	}
	QDBusVariant value_() { return m_value; }
	TCDBus::Result<QString> unit_() { return m_unit; }
private:
	Q_OBJECT
	Q_CLASSINFO("D-Bus Interface", "org.tuxclocker.StaticReadable")
	Q_PROPERTY(TCDBus::Result<QString> unit READ unit_)
	Q_PROPERTY(QDBusVariant value READ value_)

	StaticReadable m_readable;
	TCDBus::Result<QString> m_unit;
	QDBusVariant m_value;
};

// Profiles live in the daemon; this is the whole interface the GUI needs for them
class ProfilesAdaptor : public QDBusAbstractAdaptor, protected QDBusContext {
public:
	TC_AUTHORIZED_MEMBER
	explicit ProfilesAdaptor(QObject *obj, ProfileManager &profiles)
	    : QDBusAbstractAdaptor(obj), m_profiles(profiles) {
		qDBusRegisterMetaType<TCDBus::Result<QString>>();
		connect(&m_profiles, &ProfileManager::profilesChanged, this,
		    [this] { emit profilesChanged(); });
		connect(&m_profiles, &ProfileManager::activeChanged, this,
		    [this](const QString &name) { emit activeChanged(name); });
	}
	QString activeProfile_() { return m_profiles.store().activeProfile(); }
	bool applyAtStartup_() { return m_profiles.store().applyAtStartup(); }
public Q_SLOTS:
	QStringList list() { return m_profiles.store().profiles(); }
	// The profile as JSON
	TCDBus::Result<QString> get(QString name) {
		auto json = m_profiles.store().profileJson(name);
		if (json.isEmpty())
			return {true, QString{"No such profile"}};
		return {false, QString::fromUtf8(json)};
	}
	// The following return an error message on failure, otherwise an empty string
	TCDBus::Result<QString> create(QString name, QString copyFrom) {
		return change([=] { return m_profiles.create(name, copyFrom); });
	}
	TCDBus::Result<QString> rename(QString from, QString to) {
		return change([=] { return m_profiles.rename(from, to); });
	}
	TCDBus::Result<QString> remove(QString name) {
		return change([=] { return m_profiles.remove(name); });
	}
	// Makes the profile the active one and applies it
	TCDBus::Result<QString> activate(QString name) {
		return change([=] { return m_profiles.activate(name); });
	}
	// See ProfileManager::importLegacy
	TCDBus::Result<QString> importLegacy(QString json) {
		return change([=]() -> std::optional<QString> {
			auto doc = QJsonDocument::fromJson(json.toUtf8());
			if (!doc.isObject())
				return QString{"Malformed JSON"};
			return m_profiles.importLegacy(doc.object());
		});
	}
	TCDBus::Result<QString> setApplyAtStartup(bool apply) {
		return change([=] { return m_profiles.setApplyAtStartup(apply); });
	}
Q_SIGNALS:
	void profilesChanged();
	void activeChanged(QString name);
private:
	Q_OBJECT
	Q_CLASSINFO("D-Bus Interface", "org.tuxclocker.Profiles")
	Q_PROPERTY(QString activeProfile READ activeProfile_)
	Q_PROPERTY(bool applyAtStartup READ applyAtStartup_)

	TCDBus::Result<QString> change(std::function<std::optional<QString>()> action) {
		return authorized<TCDBus::Result<QString>>(
		    m_profiles, [action] { return result(action()); }, {false, QString{}});
	}
	static TCDBus::Result<QString> result(const std::optional<QString> &err) {
		return err.has_value() ? TCDBus::Result<QString>{true, *err}
				       : TCDBus::Result<QString>{false, QString{}};
	}

	ProfileManager &m_profiles;
};
