#pragma once

// Asks polkit whether the sender of a D-Bus call may change hardware settings. The check is
// asynchronous so that an authentication prompt doesn't stall curves and other calls.

#include <functional>
#include <QDBusServiceWatcher>
#include <QObject>
#include <QSet>
#include <QString>

class Authorizer : public QObject {
public:
	static constexpr const char *actionId = "org.tuxclocker.modify";

	explicit Authorizer(QObject *parent = nullptr);

	// Calls back with true if the bus name is allowed. Calls back exactly once
	void check(const QString &busName, std::function<void(bool)> callback);
private:
	Q_OBJECT

	QDBusServiceWatcher m_watcher;
	// A successful authorization is kept for as long as the client stays on the bus
	QSet<QString> m_authorized;
};
