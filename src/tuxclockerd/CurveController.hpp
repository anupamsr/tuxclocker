#pragma once

// Runs fan curves (and any other y = f(x) parametrization of a range Assignable) in
// the daemon, so they keep working without the GUI and can be undone on shutdown.

#include <Curve.hpp>
#include <CurveSpec.hpp>
#include <Device.hpp>
#include <map>
#include <optional>
#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>

class CurveController : public QObject {
public:
	explicit CurveController(QObject *parent = nullptr);

	void registerReadable(const QString &path, TuxClocker::Device::DynamicReadable readable);
	void registerAssignable(const QString &path, TuxClocker::Device::Assignable assignable);

	// Starts (or replaces) the curve of an assignable and applies it right away.
	// Fails with InvalidArgument if the assignable isn't a range, the input isn't a
	// registered DynamicReadable or the curve is malformed.
	std::optional<TuxClocker::Device::AssignmentError> setCurve(
	    const QString &assignablePath, const TuxClocker::CurveSpec &spec);
	// Stop the curve and give the assignable back to the hardware (if it can)
	void clearCurve(const QString &assignablePath);
	// Stop the curve without touching the hardware, for when a value is assigned manually
	void release(const QString &assignablePath);
	// Reset everything that's driven by a curve. Used on shutdown
	void stopAll();

	QHash<QString, TuxClocker::Device::DynamicReadable> readables() const { return m_readables; }
	std::optional<TuxClocker::CurveSpec> curve(const QString &assignablePath) const;
	QString state(const QString &assignablePath) const;
signals:
	// state is "running", "failed" or "stopped"
	void stateChanged(const QString &assignablePath, const QString &state, const QString &message);
private:
	Q_OBJECT

	enum class State { Running, Failed };
	struct Entry {
		TuxClocker::CurveSpec spec;
		TuxClocker::Curve curve;
		State state = State::Running;
		// Input that the current output was chosen for, for hysteresis
		double referenceInput = 0;
		std::optional<double> lastTarget; // Unrounded
		std::optional<double> lastAssigned;
		int failures = 0;
	};

	static constexpr int m_interval = 1000;
	static constexpr int m_maxFailures = 3;

	QTimer m_timer;
	QHash<QString, TuxClocker::Device::DynamicReadable> m_readables;
	std::map<QString, TuxClocker::Device::Assignable> m_assignables;
	std::map<QString, Entry> m_entries;

	void tick();
	void tickEntry(const QString &path, Entry &entry);
	void fail(const QString &path, Entry &entry, const QString &message);
	void removeEntry(const QString &path, bool reset);
	void updateTimer();
};
