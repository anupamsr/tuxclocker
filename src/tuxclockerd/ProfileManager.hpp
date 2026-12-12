#pragma once

// Ties the profile store to the hardware: records what gets changed into the active
// profile, remembers factory values, and applies profiles.

#include "Authorizer.hpp"
#include "CurveController.hpp"
#include "ProfileStore.hpp"

#include <CurveSpec.hpp>
#include <Device.hpp>
#include <map>
#include <optional>
#include <QJsonObject>
#include <QObject>
#include <QString>

class ProfileManager : public QObject {
public:
	ProfileManager(ProfileStore &store, CurveController &curves, QObject *parent = nullptr);

	CurveController &curves() { return m_curves; }
	ProfileStore &store() { return m_store; }
	// Optional, without one every caller is allowed
	Authorizer *authorizer() { return m_authorizer; }
	void setAuthorizer(Authorizer *a) { m_authorizer = a; }

	// name is the readable path of the node, only used to make profiles legible
	void registerAssignable(
	    const QString &path, const QString &name, TuxClocker::Device::Assignable assignable);

	// These change the hardware and, if it succeeds, the active profile
	std::optional<TuxClocker::Device::AssignmentError> assign(
	    const QString &path, TuxClocker::Device::AssignmentArgument arg);
	std::optional<TuxClocker::Device::AssignmentError> setCurve(
	    const QString &path, const TuxClocker::CurveSpec &spec);
	// Stops the curve, goes back to the factory value and forgets the setting
	std::optional<TuxClocker::Device::AssignmentError> resetToDefault(const QString &path);

	// Returns an error message on failure
	std::optional<QString> activate(const QString &profile);
	// Applies the active profile if the user asked for that. Call after all nodes are registered
	void applyAtStartup();

	std::optional<QString> create(const QString &name, const QString &copyFrom);
	std::optional<QString> remove(const QString &name);
	std::optional<QString> rename(const QString &from, const QString &to);
	std::optional<QString> setApplyAtStartup(bool);
	// Brings in profiles and factory values from the old per-user GUI configuration:
	// {"profiles": {name: [{node, value | curve}]}, "defaults": {node: value},
	//  "active": name, "applyAtStartup": bool}
	// Existing profiles are left alone and nothing is applied.
	std::optional<QString> importLegacy(const QJsonObject &);
signals:
	void profilesChanged();
	void activeChanged(const QString &name);
private:
	Q_OBJECT

	struct Node {
		QString name;
		TuxClocker::Device::Assignable assignable;
	};

	ProfileStore &m_store;
	CurveController &m_curves;
	Authorizer *m_authorizer = nullptr;
	std::map<QString, Node> m_nodes;

	std::optional<TuxClocker::Device::AssignmentError> applySetting(
	    const ProfileStore::Setting &);
	std::optional<TuxClocker::Device::AssignmentError> restoreDefault(const QString &path);
	void record(const QString &path, const ProfileStore::Setting &);
};
