#include "Authorizer.hpp"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDebug>

Authorizer::Authorizer(QObject *parent)
    : QObject(parent), m_watcher(QString{}, QDBusConnection::systemBus(),
			   QDBusServiceWatcher::WatchForUnregistration) {
	connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this,
	    [this](const QString &name) {
		    m_authorized.remove(name);
		    m_watcher.removeWatchedService(name);
	    });
}

void Authorizer::check(const QString &busName, std::function<void(bool)> callback) {
	if (m_authorized.contains(busName)) {
		callback(true);
		return;
	}

	// (sa{sv}) subject: {"system-bus-name", {"name": busName}}
	QDBusArgument subject;
	subject.beginStructure();
	subject << QString{"system-bus-name"};
	subject.beginMap(QMetaType::fromType<QString>(), QMetaType::fromType<QDBusVariant>());
	subject.beginMapEntry();
	subject << QString{"name"} << QDBusVariant{busName};
	subject.endMapEntry();
	subject.endMap();
	subject.endStructure();

	QDBusArgument details;
	details.beginMap(QMetaType::fromType<QString>(), QMetaType::fromType<QString>());
	details.endMap();

	auto msg = QDBusMessage::createMethodCall("org.freedesktop.PolicyKit1",
	    "/org/freedesktop/PolicyKit1/Authority", "org.freedesktop.PolicyKit1.Authority",
	    "CheckAuthorization");
	// Flag 1: the user may be asked to authenticate
	msg << QVariant::fromValue(subject) << QString{actionId} << QVariant::fromValue(details)
	    << 1u << QString{};

	auto call = QDBusConnection::systemBus().asyncCall(msg, 120 * 1000);
	auto watcher = new QDBusPendingCallWatcher(call, this);
	connect(watcher, &QDBusPendingCallWatcher::finished, this,
	    [this, busName, callback](QDBusPendingCallWatcher *w) {
		    w->deleteLater();
		    QDBusPendingReply<> reply = *w;
		    if (reply.isError() || reply.reply().arguments().isEmpty()) {
			    qWarning() << "polkit check failed, denying:" << reply.error().message();
			    callback(false);
			    return;
		    }
		    // (bba{ss}): is_authorized, is_challenge, details
		    // const: the non-const beginStructure() is the writing one
		    const auto arg = reply.reply().arguments().at(0).value<QDBusArgument>();
		    bool authorized = false, challenge = false;
		    arg.beginStructure();
		    arg >> authorized >> challenge;
		    arg.endStructure();
		    if (authorized) {
			    m_authorized.insert(busName);
			    m_watcher.addWatchedService(busName);
		    }
		    callback(authorized);
	    });
}
