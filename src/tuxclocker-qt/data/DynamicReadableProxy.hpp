#pragma once

#include <Device.hpp>
#include <optional>
#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>

class DynamicReadableProxy;

// Reads every dynamic readable in a single call per second and hands the values to the
// proxies. Polling stops when nothing is visible
class ReadablePoller : public QObject {
public:
	static ReadablePoller &instance();
	void add(DynamicReadableProxy *);
	void remove(DynamicReadableProxy *);
	// Keep polling while something besides the tree needs values, eg. the curve editor
	void hold(bool on);
	// Poll as soon as possible instead of waiting for the timer
	void pollNow();
private:
	Q_OBJECT

	ReadablePoller();
	bool wanted() const;
	void poll();

	static constexpr int m_updateInterval = 1000;
	QHash<QString, DynamicReadableProxy *> m_proxies;
	QTimer m_timer;
	bool m_inFlight = false;
	int m_holds = 0;
};

class DynamicReadableProxy : public QObject {
public:
	DynamicReadableProxy(QString path, std::optional<QString> unit, QObject *parent = nullptr);
	~DynamicReadableProxy();
	std::optional<QString> unit() { return m_unit; }
	QString dbusPath() { return m_path; }
	// Latest value that was an actual number
	std::optional<double> lastValue() const { return m_last; }
	bool active() const { return m_active; }
	void suspend() { m_active = false; }
	void resume();
	// Called by the poller
	void setReading(TuxClocker::Device::ReadResult);
signals:
	void valueChanged(TuxClocker::Device::ReadResult val);
private:
	Q_OBJECT

	QString m_path;
	std::optional<QString> m_unit;
	std::optional<double> m_last;
	bool m_active = true;
};
