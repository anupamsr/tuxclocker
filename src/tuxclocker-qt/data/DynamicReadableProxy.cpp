#include "DynamicReadableProxy.hpp"

#include <cmath>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>

using namespace TuxClocker::Device;

ReadablePoller &ReadablePoller::instance() {
	static ReadablePoller poller;
	return poller;
}

ReadablePoller::ReadablePoller() {
	connect(&m_timer, &QTimer::timeout, this, &ReadablePoller::poll);
	m_timer.start(m_updateInterval);
}

void ReadablePoller::add(DynamicReadableProxy *proxy) { m_proxies.insert(proxy->dbusPath(), proxy); }

void ReadablePoller::remove(DynamicReadableProxy *proxy) {
	// Another proxy might have replaced it, eg. when the model was rebuilt
	if (m_proxies.value(proxy->dbusPath()) == proxy)
		m_proxies.remove(proxy->dbusPath());
}

void ReadablePoller::hold(bool on) {
	m_holds = qMax(0, m_holds + (on ? 1 : -1));
	if (on)
		pollNow();
}

void ReadablePoller::pollNow() { poll(); }

bool ReadablePoller::wanted() const {
	if (m_holds > 0)
		return true;
	for (auto proxy : m_proxies)
		if (proxy->active())
			return true;
	return false;
}

void ReadablePoller::poll() {
	// A slow daemon shouldn't make calls pile up
	if (m_inFlight || !wanted())
		return;
	m_inFlight = true;

	QDBusInterface iface{"org.tuxclocker", "/", "org.tuxclocker", QDBusConnection::systemBus()};
	auto watcher = new QDBusPendingCallWatcher{iface.asyncCall("readAll")};
	connect(watcher, &QDBusPendingCallWatcher::finished, this,
	    [this](QDBusPendingCallWatcher *call) {
		    call->deleteLater();
		    m_inFlight = false;

		    QDBusPendingReply<QString> reply = *call;
		    if (!reply.isValid()) {
			    for (auto proxy : m_proxies)
				    if (proxy->active())
					    proxy->setReading(ReadError::UnknownError);
			    return;
		    }
		    auto readings = QJsonDocument::fromJson(reply.value().toUtf8()).object();
		    // Proxies can be removed from the hash by their owners' slots
		    auto proxies = m_proxies;
		    for (auto it = proxies.begin(); it != proxies.end(); ++it) {
			    auto value = readings.value(it.key());
			    if (value.isDouble()) {
				    auto d = value.toDouble();
				    if (std::floor(d) == d && std::abs(d) < 1e9)
					    it.value()->setReading(ReadableValue{static_cast<int>(d)});
				    else
					    it.value()->setReading(ReadableValue{d});
			    } else
				    it.value()->setReading(ReadError::UnknownError);
		    }
	    });
}

DynamicReadableProxy::DynamicReadableProxy(
    QString path, std::optional<QString> unit, QObject *parent)
    : QObject(parent), m_path(path), m_unit(unit) {
	ReadablePoller::instance().add(this);
}

DynamicReadableProxy::~DynamicReadableProxy() { ReadablePoller::instance().remove(this); }

void DynamicReadableProxy::resume() {
	if (!m_active) {
		m_active = true;
		ReadablePoller::instance().pollNow();
	}
}

void DynamicReadableProxy::setReading(ReadResult res) {
	std::optional<double> fresh;
	if (auto v = std::get_if<ReadableValue>(&res)) {
		if (auto i = std::get_if<int>(v))
			fresh = *i;
		else if (auto d = std::get_if<double>(v))
			fresh = *d;
		if (fresh)
			m_last = fresh;
	} else
		m_last = std::nullopt;

	if (fresh) {
		m_history.push_back({QDateTime::currentMSecsSinceEpoch(), *fresh});
		if (m_history.size() > maxHistory)
			m_history.pop_front();
	}

	// Hidden rows don't need updates, but the value is kept for curve markers
	if (m_active)
		emit valueChanged(res);
}
