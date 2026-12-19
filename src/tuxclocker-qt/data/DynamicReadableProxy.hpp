#pragma once

#include <Device.hpp>
#include <deque>
#include <optional>
#include <QHash>
#include <QtGlobal>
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
	struct Sample {
		qint64 msecs; // Since the epoch
		double value;
	};
	// 15 minutes at the poll rate
	static constexpr size_t maxHistory = 900;

	DynamicReadableProxy(QString path, std::optional<QString> unit, QObject *parent = nullptr);
	~DynamicReadableProxy();
	std::optional<QString> unit() { return m_unit; }
	QString dbusPath() { return m_path; }
	// Latest value that was an actual number
	std::optional<double> lastValue() const { return m_last; }
	// Numeric readings, oldest first. Kept even while the row is hidden
	const std::deque<Sample> &history() const { return m_history; }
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
	std::deque<Sample> m_history;
	bool m_active = true;
};
