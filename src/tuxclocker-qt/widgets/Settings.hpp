#pragma once

#include <QWidget>

class QCheckBox;
class QLabel;
class QListWidget;
class QPushButton;

struct SettingsData {
	bool useTrayIcon = false;
};

// Settings of this program, and the daemon's profiles (which are system-wide)
class Settings : public QWidget {
public:
	explicit Settings(QWidget *parent = nullptr);

	static SettingsData readSettings();
	// Reloads profiles from the daemon
	void refresh();
signals:
	void cancelled();
	void settingsSaved(SettingsData);
	// The active profile was changed here, so the device tree is out of date
	void activeProfileChanged();
private:
	void writeSettings(SettingsData);
	void runProfileCall(const QString &method, const QVariantList &args, bool reload = false);
	QString selectedProfile() const;
	void updateButtons();

	QCheckBox *m_applyAtStartup;
	QCheckBox *m_useTrayIcon;
	QListWidget *m_profileView;
	QLabel *m_status;
	QPushButton *m_activate, *m_duplicate, *m_rename, *m_remove;
	QString m_active;

	Q_OBJECT
};
