#pragma once

// Asynchronous access to the daemon's org.tuxclocker.Profiles interface

#include <functional>
#include <optional>
#include <QObject>
#include <QStringList>
#include <QVariantList>

namespace ProfilesClient {

struct State {
	QStringList profiles;
	QString active;
	bool applyAtStartup = false;
};

// error is empty on success. The callbacks aren't called if ctx is deleted first
void call(QObject *ctx, const QString &method, const QVariantList &args,
    std::function<void(QString error)> done);
void fetch(QObject *ctx, std::function<void(std::optional<State>, QString error)> done);

// Text for a failed D-Bus call
QString errorText(const QString &name, const QString &message);

} // namespace ProfilesClient
