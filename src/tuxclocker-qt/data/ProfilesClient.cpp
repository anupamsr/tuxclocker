#include "ProfilesClient.hpp"

#include <DBusTypes.hpp>
#include <libintl.h>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QPointer>

#define _(String) gettext(String)

namespace TCD = TuxClocker::DBus;

Q_DECLARE_METATYPE(TCD::Result<QString>)

namespace ProfilesClient {

static QDBusInterface iface() {
	return QDBusInterface{
	    "org.tuxclocker", "/", "org.tuxclocker.Profiles", QDBusConnection::systemBus()};
}

QString errorText(const QString &name, const QString &message) {
	if (name == "org.tuxclocker.Error.NotAuthorized")
		return _("Permission denied");
	return message;
}

void call(QObject *ctx, const QString &method, const QVariantList &args,
    std::function<void(QString)> done) {
	qDBusRegisterMetaType<TCD::Result<QString>>();
	auto profiles = iface();
	// Outlast polkit's 120 s authentication prompt, see AssignableProxy
	profiles.setTimeout(130 * 1000);
	auto watcher = new QDBusPendingCallWatcher{profiles.asyncCallWithArgumentList(method, args)};

	QPointer<QObject> guard{ctx};
	QObject::connect(watcher, &QDBusPendingCallWatcher::finished, watcher,
	    [=](QDBusPendingCallWatcher *call) {
		    call->deleteLater();
		    if (!guard)
			    return;
		    QDBusPendingReply<TCD::Result<QString>> reply = *call;
		    if (!reply.isValid())
			    done(errorText(reply.error().name(), reply.error().message()));
		    else if (reply.value().error)
			    done(reply.value().value.isEmpty() ? QString{_("Unknown error")}
							       : reply.value().value);
		    else
			    done(QString{});
	    });
}

void fetch(QObject *ctx, std::function<void(std::optional<State>, QString)> done) {
	QPointer<QObject> guard{ctx};

	auto listWatcher = new QDBusPendingCallWatcher{iface().asyncCall("list")};
	QObject::connect(listWatcher, &QDBusPendingCallWatcher::finished, listWatcher,
	    [=](QDBusPendingCallWatcher *listCall) {
		    listCall->deleteLater();
		    if (!guard)
			    return;
		    QDBusPendingReply<QStringList> list = *listCall;
		    if (!list.isValid())
			    return done(std::nullopt, list.error().message());

		    QDBusInterface props{"org.tuxclocker", "/", "org.freedesktop.DBus.Properties",
			QDBusConnection::systemBus()};
		    auto propWatcher = new QDBusPendingCallWatcher{
			props.asyncCall("GetAll", "org.tuxclocker.Profiles")};
		    QObject::connect(propWatcher, &QDBusPendingCallWatcher::finished, propWatcher,
			[=](QDBusPendingCallWatcher *propCall) {
				propCall->deleteLater();
				if (!guard)
					return;
				QDBusPendingReply<QVariantMap> all = *propCall;
				if (!all.isValid())
					return done(std::nullopt, all.error().message());
				State state;
				state.profiles = list.value();
				state.active = all.value().value("activeProfile").toString();
				state.applyAtStartup = all.value().value("applyAtStartup").toBool();
				done(state, QString{});
			});
	    });
}

} // namespace ProfilesClient
