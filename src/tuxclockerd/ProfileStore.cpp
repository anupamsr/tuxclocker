#include "ProfileStore.hpp"

#include <algorithm>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QDebug>
#include <vector>

static QJsonObject toJson(const ProfileStore::Setting &s) {
	QJsonObject o{{"name", s.name}, {"node", s.node}};
	if (s.curve.has_value())
		o["curve"] = *s.curve;
	else
		o["value"] = s.value;
	return o;
}

static std::optional<ProfileStore::Setting> settingFromJson(const QJsonObject &o) {
	if (!o["node"].isString() || o["node"].toString().isEmpty())
		return std::nullopt;
	ProfileStore::Setting s;
	s.node = o["node"].toString();
	s.name = o["name"].toString();
	if (o["curve"].isObject())
		s.curve = o["curve"].toObject();
	else if (o.contains("value") && !o["value"].isObject() && !o["value"].isArray())
		s.value = o["value"];
	else
		return std::nullopt;
	return s;
}

// Sorted by name, so changing one setting is a one-line diff
static QJsonArray settingsJson(const ProfileStore::Profile &profile) {
	std::vector<ProfileStore::Setting> sorted;
	for (auto &[node, s] : profile)
		sorted.push_back(s);
	std::sort(sorted.begin(), sorted.end(), [](auto &l, auto &r) {
		return std::tie(l.name, l.node) < std::tie(r.name, r.node);
	});
	QJsonArray arr;
	for (auto &s : sorted)
		arr.append(toJson(s));
	return arr;
}

static std::optional<QJsonObject> readJson(const QString &path) {
	QFile file{path};
	if (!file.open(QIODevice::ReadOnly))
		return std::nullopt;
	QJsonParseError err;
	auto doc = QJsonDocument::fromJson(file.readAll(), &err);
	if (err.error != QJsonParseError::NoError || !doc.isObject()) {
		qWarning() << "Ignoring malformed" << path << err.errorString();
		return std::nullopt;
	}
	return doc.object();
}

static std::optional<QString> writeJson(const QString &path, const QJsonObject &obj) {
	QSaveFile file{path};
	if (!file.open(QIODevice::WriteOnly))
		return QString{"Couldn't write %1: %2"}.arg(path, file.errorString());
	file.write(QJsonDocument{obj}.toJson(QJsonDocument::Indented));
	if (!file.commit())
		return QString{"Couldn't write %1: %2"}.arg(path, file.errorString());
	return std::nullopt;
}

ProfileStore::ProfileStore(const QString &configDir, const QString &stateDir)
    : m_profilesDir(configDir + "/profiles"), m_stateDir(stateDir) {
	QDir{}.mkpath(m_profilesDir);
	QDir{}.mkpath(m_stateDir);

	loadProfiles();
	if (!m_profiles.count(defaultProfileName)) {
		m_profiles[defaultProfileName] = {};
		if (auto err = saveProfile(defaultProfileName))
			qWarning() << *err;
	}
	loadState();
	loadDefaults();
}

bool ProfileStore::validName(const QString &name) {
	static const QRegularExpression re{"^[A-Za-z0-9][A-Za-z0-9 _.-]{0,63}$"};
	return re.match(name).hasMatch();
}

QString ProfileStore::profilePath(const QString &name) const {
	return m_profilesDir + "/" + name + ".json";
}

void ProfileStore::loadProfiles() {
	for (auto &fi : QDir{m_profilesDir}.entryInfoList({"*.json"}, QDir::Files)) {
		auto name = fi.completeBaseName();
		if (!validName(name)) {
			qWarning() << "Ignoring profile with an unsupported name:" << fi.fileName();
			continue;
		}
		auto obj = readJson(fi.absoluteFilePath());
		if (!obj.has_value())
			continue;
		Profile profile;
		for (auto v : (*obj)["settings"].toArray()) {
			auto s = settingFromJson(v.toObject());
			if (s.has_value())
				profile[s->node] = *s;
			else
				qWarning() << "Skipping malformed setting in" << fi.fileName();
		}
		m_profiles[name] = profile;
	}
}

void ProfileStore::loadState() {
	auto obj = readJson(m_stateDir + "/state.json");
	if (!obj.has_value())
		return;
	auto active = (*obj)["activeProfile"].toString();
	if (m_profiles.count(active))
		m_active = active;
	m_applyAtStartup = (*obj)["applyAtStartup"].toBool();
}

void ProfileStore::loadDefaults() {
	auto obj = readJson(m_stateDir + "/defaults.json");
	if (!obj.has_value())
		return;
	for (auto v : (*obj)["defaults"].toArray()) {
		auto s = settingFromJson(v.toObject());
		if (s.has_value())
			m_defaults[s->node] = *s;
	}
}

std::optional<QString> ProfileStore::saveProfile(const QString &name) {
	QJsonObject obj{{"version", 1}, {"settings", settingsJson(m_profiles.at(name))}};
	return writeJson(profilePath(name), obj);
}

std::optional<QString> ProfileStore::saveState() {
	return writeJson(m_stateDir + "/state.json",
	    {{"version", 1}, {"activeProfile", m_active}, {"applyAtStartup", m_applyAtStartup}});
}

std::optional<QString> ProfileStore::saveDefaults() {
	return writeJson(
	    m_stateDir + "/defaults.json", {{"version", 1}, {"defaults", settingsJson(m_defaults)}});
}

QStringList ProfileStore::profiles() const {
	QStringList names;
	for (auto &[name, profile] : m_profiles)
		names.append(name);
	return names;
}

std::optional<ProfileStore::Profile> ProfileStore::profile(const QString &name) const {
	auto it = m_profiles.find(name);
	if (it == m_profiles.end())
		return std::nullopt;
	return it->second;
}

QByteArray ProfileStore::profileJson(const QString &name) const {
	auto it = m_profiles.find(name);
	if (it == m_profiles.end())
		return {};
	return QJsonDocument{QJsonObject{{"version", 1}, {"settings", settingsJson(it->second)}}}
	    .toJson(QJsonDocument::Indented);
}

std::optional<QString> ProfileStore::create(const QString &name, const QString &copyFrom) {
	if (!validName(name))
		return QString{"Invalid profile name"};
	if (m_profiles.count(name))
		return QString{"Profile already exists"};
	Profile profile;
	if (!copyFrom.isEmpty()) {
		auto it = m_profiles.find(copyFrom);
		if (it == m_profiles.end())
			return QString{"No such profile to copy from"};
		profile = it->second;
	}
	m_profiles[name] = profile;
	return saveProfile(name);
}

std::optional<QString> ProfileStore::remove(const QString &name) {
	if (name == defaultProfileName)
		return QString{"The default profile can't be removed"};
	if (!m_profiles.count(name))
		return QString{"No such profile"};
	QFile::remove(profilePath(name));
	m_profiles.erase(name);
	if (m_active == name) {
		m_active = defaultProfileName;
		return saveState();
	}
	return std::nullopt;
}

std::optional<QString> ProfileStore::rename(const QString &from, const QString &to) {
	if (from == defaultProfileName)
		return QString{"The default profile can't be renamed"};
	if (!validName(to))
		return QString{"Invalid profile name"};
	if (!m_profiles.count(from))
		return QString{"No such profile"};
	if (m_profiles.count(to))
		return QString{"Profile already exists"};

	m_profiles[to] = m_profiles.at(from);
	if (auto err = saveProfile(to)) {
		m_profiles.erase(to);
		return err;
	}
	QFile::remove(profilePath(from));
	m_profiles.erase(from);
	if (m_active == from) {
		m_active = to;
		return saveState();
	}
	return std::nullopt;
}

std::optional<QString> ProfileStore::record(const QString &profile, const Setting &setting) {
	auto it = m_profiles.find(profile);
	if (it == m_profiles.end())
		return QString{"No such profile"};
	it->second[setting.node] = setting;
	return saveProfile(profile);
}

std::optional<QString> ProfileStore::erase(const QString &profile, const QString &node) {
	auto it = m_profiles.find(profile);
	if (it == m_profiles.end())
		return QString{"No such profile"};
	if (!it->second.erase(node))
		return std::nullopt;
	return saveProfile(profile);
}

std::optional<QString> ProfileStore::setActiveProfile(const QString &name) {
	if (!m_profiles.count(name))
		return QString{"No such profile"};
	m_active = name;
	return saveState();
}

std::optional<QString> ProfileStore::setApplyAtStartup(bool apply) {
	m_applyAtStartup = apply;
	return saveState();
}

std::optional<ProfileStore::Setting> ProfileStore::defaultFor(const QString &node) const {
	auto it = m_defaults.find(node);
	if (it == m_defaults.end())
		return std::nullopt;
	return it->second;
}

void ProfileStore::setDefaultIfAbsent(const Setting &setting) {
	if (m_defaults.count(setting.node))
		return;
	m_defaults[setting.node] = setting;
	if (auto err = saveDefaults())
		qWarning() << *err;
}

void ProfileStore::setDefault(const Setting &setting) {
	m_defaults[setting.node] = setting;
	if (auto err = saveDefaults())
		qWarning() << *err;
}
