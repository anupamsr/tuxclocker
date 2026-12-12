#include "Migration.hpp"

#include "ProfilesClient.hpp"

#include <CurveSpec.hpp>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

// Setting keys are node paths with '/' replaced with '-'
static QString fromSettingsPath(QString path) { return path.replace('-', '/'); }

// Value of a setting: a number, or a curve in JSON
static bool convert(const QVariant &v, QJsonObject &entry) {
	if (v.userType() == QMetaType::QString && v.toString().startsWith('{')) {
		auto spec = TuxClocker::CurveSpec::fromJson(v.toString());
		if (!spec.has_value())
			return false;
		entry["curve"] = spec->toJson();
		return true;
	}
	// INI-backed QSettings reads plain numbers back as QString, so parse strings too
	bool ok = false;
	auto d = v.toDouble(&ok);
	if (!ok)
		return false;
	entry["value"] = d;
	return true;
}

namespace Migration {

bool needed() {
	QSettings s{"tuxclocker"};
	if (s.value("migrated", false).toBool())
		return false;
	return s.childGroups().contains("profiles") || s.childGroups().contains("assignableDefaults");
}

void run(QObject *ctx, std::function<void(bool, QString)> cb) {
	QSettings s{"tuxclocker"};

	QJsonObject profiles;
	s.beginGroup("profiles");
	for (auto &name : s.childGroups()) {
		s.beginGroup(name);
		QJsonArray entries;
		for (auto &key : s.childKeys()) {
			QJsonObject entry{{"node", fromSettingsPath(key)}};
			if (convert(s.value(key), entry))
				entries.append(entry);
			else
				qWarning("Not migrating malformed setting %s of profile %s",
				    qPrintable(key), qPrintable(name));
		}
		s.endGroup();
		profiles[name] = entries;
	}
	s.endGroup();

	QJsonObject defaults;
	s.beginGroup("assignableDefaults");
	for (auto &key : s.childKeys()) {
		QJsonObject entry;
		if (convert(s.value(key), entry) && entry.contains("value"))
			defaults[fromSettingsPath(key)] = entry["value"];
	}
	s.endGroup();

	QJsonObject legacy{{"profiles", profiles}, {"defaults", defaults}};
	if (s.value("usingProfile").toBool()) {
		legacy["active"] = s.value("currentProfile").toString();
		// The old option applied the profile when the GUI started
		legacy["applyAtStartup"] = s.value("autoApplyProfile").toBool();
	}

	auto json = QString::fromUtf8(QJsonDocument{legacy}.toJson(QJsonDocument::Compact));
	ProfilesClient::call(ctx, "importLegacy", {json}, [=](QString error) {
		if (error.isEmpty()) {
			QSettings after{"tuxclocker"};
			after.setValue("migrated", true);
		}
		cb(error.isEmpty(), error);
	});
}

} // namespace Migration
