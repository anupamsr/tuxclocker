#pragma once

// Acts as a buffer for unapplied assignables and applies them asynchronously through the
// daemon. Curves are run by the daemon, so this only forwards them

#include <CurveSpec.hpp>
#include <Device.hpp>
#include <optional>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QObject>
#include <QVariant>

namespace TC = TuxClocker;

Q_DECLARE_METATYPE(TuxClocker::CurveSpec)

class AssignableProxy : public QObject {
public:
	struct State {
		std::optional<TC::CurveSpec> curve;
		// Running, failed or stopped
		QString curveState;
		// Whether the active profile changes this node
		bool inProfile = false;
		bool hasReset = false;
	};

	AssignableProxy(QString path, State state, QObject *parent = nullptr);
	// Sends the pending value (a number or a CurveSpec) to the daemon
	void apply();
	// Return to the factory value or automatic control, forgetting the profile setting
	void resetToDefault();
	// Asks the daemon what the value is now
	void refreshCurrentValue();
	void setValue(QVariant v) { m_value = v; }
	QVariant targetValue() { return m_value; }
	// Curve the daemon is running for this node
	std::optional<TC::CurveSpec> curve() const { return m_state.curve; }
	QString curveState() const { return m_state.curveState; }
	bool inProfile() const { return m_state.inProfile; }
	bool hasReset() const { return m_state.hasReset; }
	// Whether resetToDefault does anything
	bool modified() const { return m_state.inProfile || m_state.curve.has_value(); }
	QString dbusPath() const { return m_path; }
	// Human-readable form of an AssignmentError
	static QString errorText(TC::Device::AssignmentError);
signals:
	// Value is the one that was sent, and invalid for a reset
	void applied(std::optional<TC::Device::AssignmentError>, QVariant value);
	void currentValueChanged(std::optional<TC::Device::AssignmentArgument>);
	// The daemon started or stopped running a curve
	void curveChanged();
	void curveStateChanged(QString state, QString message);
private slots:
	void onCurveState(QString state, QString message);
private:
	Q_OBJECT

	void call(const QString &method, const QVariantList &args, QVariant sent);

	QString m_path;
	QVariant m_value;
	State m_state;
	QDBusInterface m_iface;
};
