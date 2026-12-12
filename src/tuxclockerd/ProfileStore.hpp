#pragma once

// Persistence for system-wide profiles, factory defaults and daemon state.
//   <configDir>/profiles/<name>.json   one file per profile, meant to be diffed and tracked
//   <stateDir>/state.json              active profile, whether to apply it at startup
//   <stateDir>/defaults.json           values nodes had before we first changed them

#include <map>
#include <optional>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <QStringList>

class ProfileStore {
public:
	struct Setting {
		// Readable path of the node, for people looking at the file
		QString name;
		// DBus path, the actual key
		QString node;
		QJsonValue value;
		// Set instead of value if the node is driven by a curve (CurveSpec as JSON)
		std::optional<QJsonObject> curve;
	};
	using Profile = std::map<QString, Setting>;

	static constexpr const char *defaultProfileName = "Default";

	// Creates the directories and the Default profile if they're missing
	ProfileStore(const QString &configDir, const QString &stateDir);

	// Profile names become file names, so keep them boring
	static bool validName(const QString &);

	QStringList profiles() const;
	std::optional<Profile> profile(const QString &name) const;
	QByteArray profileJson(const QString &name) const;

	// The mutating functions return an error message on failure
	std::optional<QString> create(const QString &name, const QString &copyFrom = QString{});
	std::optional<QString> remove(const QString &name);
	std::optional<QString> rename(const QString &from, const QString &to);
	// Add or replace a setting
	std::optional<QString> record(const QString &profile, const Setting &);
	std::optional<QString> erase(const QString &profile, const QString &node);

	QString activeProfile() const { return m_active; }
	std::optional<QString> setActiveProfile(const QString &name);
	bool applyAtStartup() const { return m_applyAtStartup; }
	std::optional<QString> setApplyAtStartup(bool);

	std::optional<Setting> defaultFor(const QString &node) const;
	// Only stores if there's no default yet
	void setDefaultIfAbsent(const Setting &);
	// Replaces an existing default, for values known to predate ours
	void setDefault(const Setting &);
private:
	QString m_profilesDir, m_stateDir;
	std::map<QString, Profile> m_profiles;
	QString m_active = defaultProfileName;
	bool m_applyAtStartup = false;
	std::map<QString, Setting> m_defaults;

	void loadProfiles();
	void loadState();
	void loadDefaults();
	std::optional<QString> saveProfile(const QString &name);
	std::optional<QString> saveState();
	std::optional<QString> saveDefaults();
	QString profilePath(const QString &name) const;
};
