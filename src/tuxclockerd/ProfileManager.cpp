#include "ProfileManager.hpp"

#include <QDebug>
#include <QJsonDocument>
#include <type_traits>
#include <variant>

using namespace TuxClocker;
using namespace TuxClocker::Device;

static QJsonValue toJson(const AssignmentArgument &arg) {
	return std::visit(
	    [](auto v) -> QJsonValue {
		    if constexpr (std::is_same_v<decltype(v), uint>)
			    return static_cast<qint64>(v);
		    else
			    return v;
	    },
	    arg);
}

// The kind of argument is decided by what the assignable accepts
static std::optional<AssignmentArgument> fromJson(Assignable &a, const QJsonValue &value) {
	if (!value.isDouble())
		return std::nullopt;
	if (std::holds_alternative<EnumerationVec>(a.assignableInfo()))
		return AssignmentArgument{static_cast<uint>(value.toInt())};
	auto range = std::get<RangeInfo>(a.assignableInfo());
	if (std::holds_alternative<Range<double>>(range))
		return AssignmentArgument{value.toDouble()};
	return AssignmentArgument{value.toInt()};
}

ProfileManager::ProfileManager(ProfileStore &store, CurveController &curves, QObject *parent)
    : QObject(parent), m_store(store), m_curves(curves) {}

void ProfileManager::registerAssignable(
    const QString &path, const QString &name, Assignable assignable) {
	m_nodes.insert_or_assign(path, Node{name, assignable});
	m_curves.registerAssignable(path, assignable);

	// Nodes that can hand control back to the hardware don't need a stored value
	if (assignable.hasReset())
		return;
	auto current = assignable.currentValue();
	if (current.has_value())
		m_store.setDefaultIfAbsent({name, path, toJson(*current), std::nullopt});
}

void ProfileManager::record(const QString &path, const ProfileStore::Setting &setting) {
	if (auto err = m_store.record(m_store.activeProfile(), setting))
		qWarning() << "Couldn't save" << path << ":" << *err;
}

std::optional<AssignmentError> ProfileManager::assign(const QString &path, AssignmentArgument arg) {
	auto it = m_nodes.find(path);
	if (it == m_nodes.end())
		return AssignmentError::InvalidArgument;
	m_curves.release(path);
	auto err = it->second.assignable.assign(arg);
	if (!err.has_value())
		record(path, {it->second.name, path, toJson(arg), std::nullopt});
	return err;
}

std::optional<AssignmentError> ProfileManager::setCurve(const QString &path, const CurveSpec &spec) {
	auto err = m_curves.setCurve(path, spec);
	if (!err.has_value())
		record(path, {m_nodes.at(path).name, path, QJsonValue{}, spec.toJson()});
	return err;
}

std::optional<AssignmentError> ProfileManager::restoreDefault(const QString &path) {
	auto it = m_nodes.find(path);
	if (it == m_nodes.end())
		return AssignmentError::InvalidArgument;
	auto &assignable = it->second.assignable;

	m_curves.release(path);
	if (assignable.hasReset())
		return assignable.reset();

	auto def = m_store.defaultFor(path);
	if (!def.has_value())
		return AssignmentError::InvalidArgument;
	auto arg = fromJson(assignable, def->value);
	if (!arg.has_value())
		return AssignmentError::InvalidArgument;
	return assignable.assign(*arg);
}

std::optional<AssignmentError> ProfileManager::resetToDefault(const QString &path) {
	auto err = restoreDefault(path);
	if (!err.has_value())
		m_store.erase(m_store.activeProfile(), path);
	return err;
}

std::optional<AssignmentError> ProfileManager::applySetting(const ProfileStore::Setting &s) {
	auto it = m_nodes.find(s.node);
	if (it == m_nodes.end())
		return AssignmentError::InvalidArgument;
	if (s.curve.has_value()) {
		auto spec = CurveSpec::fromJson(*s.curve);
		if (!spec.has_value())
			return AssignmentError::InvalidArgument;
		return m_curves.setCurve(s.node, *spec);
	}
	auto arg = fromJson(it->second.assignable, s.value);
	if (!arg.has_value())
		return AssignmentError::InvalidArgument;
	m_curves.release(s.node);
	return it->second.assignable.assign(*arg);
}

std::optional<QString> ProfileManager::activate(const QString &name) {
	auto next = m_store.profile(name);
	if (!next.has_value())
		return QString{"No such profile"};
	auto previous = m_store.profile(m_store.activeProfile());

	// Whatever the old profile changed and the new one doesn't has to go back to
	// factory values, otherwise profiles would pile up on each other
	if (previous.has_value()) {
		for (auto &[path, setting] : *previous) {
			if (next->count(path) || !m_nodes.count(path))
				continue;
			if (restoreDefault(path).has_value())
				qWarning() << "Couldn't restore" << setting.name;
		}
	}
	for (auto &[path, setting] : *next) {
		if (!m_nodes.count(path)) {
			qWarning() << "Skipping" << setting.name << "- the device isn't present";
			continue;
		}
		// One failing setting shouldn't keep the rest from being applied
		if (applySetting(setting).has_value())
			qWarning() << "Couldn't apply" << setting.name;
	}

	if (auto err = m_store.setActiveProfile(name))
		return err;
	emit activeChanged(name);
	return std::nullopt;
}

void ProfileManager::applyAtStartup() {
	if (!m_store.applyAtStartup())
		return;
	auto profile = m_store.profile(m_store.activeProfile());
	if (!profile.has_value())
		return;
	for (auto &[path, setting] : *profile) {
		if (!m_nodes.count(path)) {
			qWarning() << "Skipping" << setting.name << "- the device isn't present";
			continue;
		}
		if (applySetting(setting).has_value())
			qWarning() << "Couldn't apply" << setting.name;
	}
}

std::optional<QString> ProfileManager::create(const QString &name, const QString &copyFrom) {
	auto err = m_store.create(name, copyFrom);
	if (!err.has_value())
		emit profilesChanged();
	return err;
}

std::optional<QString> ProfileManager::remove(const QString &name) {
	if (name == ProfileStore::defaultProfileName)
		return QString{"The default profile can't be removed"};
	// Leave the hardware in the state of the profile that takes over
	if (m_store.activeProfile() == name) {
		if (auto err = activate(ProfileStore::defaultProfileName))
			return err;
	}
	auto err = m_store.remove(name);
	if (!err.has_value())
		emit profilesChanged();
	return err;
}

std::optional<QString> ProfileManager::rename(const QString &from, const QString &to) {
	auto wasActive = m_store.activeProfile() == from;
	auto err = m_store.rename(from, to);
	if (!err.has_value()) {
		emit profilesChanged();
		if (wasActive)
			emit activeChanged(to);
	}
	return err;
}

std::optional<QString> ProfileManager::setApplyAtStartup(bool apply) {
	return m_store.setApplyAtStartup(apply);
}
