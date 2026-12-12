#include "AssignableProxy.hpp"

#include <DBusTypes.hpp>
#include <libintl.h>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

#define _(String) gettext(String)

namespace TCD = TuxClocker::DBus;

using namespace TuxClocker::Device;

Q_DECLARE_METATYPE(TCD::Result<int>)
Q_DECLARE_METATYPE(TCD::Result<QString>)
Q_DECLARE_METATYPE(TCD::Result<QDBusVariant>)

AssignableProxy::AssignableProxy(QString path, State state, QObject *parent)
    : QObject(parent), m_path(path), m_state(state),
      m_iface("org.tuxclocker", path, "org.tuxclocker.Assignable", QDBusConnection::systemBus()) {
	qDBusRegisterMetaType<TCD::Result<int>>();
	qDBusRegisterMetaType<TCD::Result<QString>>();
	qDBusRegisterMetaType<TCD::Result<QDBusVariant>>();
	// Changes wait for polkit, which gives the user 120 s to authenticate. With the
	// default 25 s we'd report a failure for a change the daemon goes on to make
	m_iface.setTimeout(130 * 1000);

	QDBusConnection::systemBus().connect("org.tuxclocker", path, "org.tuxclocker.Assignable",
	    "curveStateChanged", this, SLOT(onCurveState(QString, QString)));
}

QString AssignableProxy::errorText(AssignmentError err) {
	switch (err) {
	case AssignmentError::InvalidArgument:
		return _("Invalid argument");
	case AssignmentError::InvalidType:
		return _("Invalid type");
	case AssignmentError::NoPermission:
		return _("Permission denied");
	case AssignmentError::OutOfRange:
		return _("Value out of range");
	default:
		return _("Unknown error");
	}
}

void AssignableProxy::apply() {
	// A value hasn't been set yet
	if (m_value.isNull())
		return;

	auto value = m_value;
	// Indicate that there's no pending value to apply by making value invalid
	m_value = QVariant();

	if (value.canConvert<TC::CurveSpec>())
		call("setCurve", {value.value<TC::CurveSpec>().toJsonString()}, value);
	else
		// Use QDBusVariant since otherwise tries to call with the wrong signature
		call("assign", {QVariant::fromValue(QDBusVariant{value})}, value);
}

void AssignableProxy::resetToDefault() { call("resetToDefault", {}, QVariant()); }

void AssignableProxy::call(const QString &method, const QVariantList &args, QVariant sent) {
	auto watcher = new QDBusPendingCallWatcher{m_iface.asyncCallWithArgumentList(method, args)};

	connect(watcher, &QDBusPendingCallWatcher::finished, this,
	    [=](QDBusPendingCallWatcher *call) {
		    call->deleteLater();
		    QDBusPendingReply<TCD::Result<int>> reply = *call;

		    std::optional<AssignmentError> err;
		    if (!reply.isValid()) {
			    // Daemon denied access or went away
			    err = (reply.error().name() == "org.tuxclocker.Error.NotAuthorized" ||
				      reply.error().type() == QDBusError::AccessDenied)
				      ? AssignmentError::NoPermission
				      : AssignmentError::UnknownError;
		    } else if (reply.value().error)
			    err = static_cast<AssignmentError>(reply.value().value);

		    if (!err.has_value()) {
			    if (method == "setCurve") {
				    m_state.curve = sent.value<TC::CurveSpec>();
				    m_state.curveState = "running";
				    m_state.inProfile = true;
				    emit curveChanged();
			    } else if (method == "assign") {
				    m_state.curve = std::nullopt;
				    m_state.curveState = "stopped";
				    m_state.inProfile = true;
				    emit curveChanged();
			    } else {
				    m_state.curve = std::nullopt;
				    m_state.curveState = "stopped";
				    m_state.inProfile = false;
				    emit curveChanged();
			    }
		    }
		    emit applied(err, sent);
		    if (!err.has_value() && method == "resetToDefault")
			    refreshCurrentValue();
	    });
}

// DBus type to the more precise C++ type
static std::optional<AssignmentArgument> toAssignmentArgument(TCD::Result<QDBusVariant> res) {
	if (res.error)
		return std::nullopt;

	auto v = res.value.variant();
	switch (static_cast<QMetaType::Type>(v.typeId())) {
	case QMetaType::Int:
		return v.value<int>();
	case QMetaType::UInt:
		return v.value<uint>();
	case QMetaType::Double:
		return v.value<double>();
	default:
		return std::nullopt;
	}
}

void AssignableProxy::refreshCurrentValue() {
	auto watcher = new QDBusPendingCallWatcher{m_iface.asyncCall("currentValue")};
	connect(watcher, &QDBusPendingCallWatcher::finished, this,
	    [=](QDBusPendingCallWatcher *call) {
		    call->deleteLater();
		    QDBusPendingReply<TCD::Result<QDBusVariant>> reply = *call;
		    if (reply.isValid())
			    emit currentValueChanged(toAssignmentArgument(reply.value()));
	    });
}

void AssignableProxy::onCurveState(QString state, QString message) {
	m_state.curveState = state;
	emit curveStateChanged(state, message);
}
