#include "Settings.hpp"

#include <Globals.hpp>
#include <libintl.h>
#include <ProfilesClient.hpp>
#include <QCheckBox>
#include <QFont>
#include <QGridLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>

#define _(String) gettext(String)

static constexpr auto defaultProfile = "Default";

Settings::Settings(QWidget *parent) : QWidget(parent) {
	auto layout = new QGridLayout{this};

	auto label = new QLabel{this};
	// Bigger and bolder text
	QFont biggerPoint{};
	biggerPoint.setBold(true);
	biggerPoint.setPointSize(biggerPoint.pointSize() + 4);
	label->setTextFormat(Qt::RichText);
	label->setFont(biggerPoint);
	label->setText(_("Settings"));

	auto profileLabel = new QLabel{_("Profiles (shared by all users, kept by the daemon)"), this};

	m_profileView = new QListWidget{this};
	m_profileView->setSelectionMode(QAbstractItemView::SingleSelection);

	m_activate = new QPushButton{_("Activate"), this};
	m_activate->setToolTip(_("Apply the profile's settings and make it the active one"));
	auto add = new QPushButton{_("New"), this};
	add->setToolTip(_("Create a profile from the current state of the active profile"));
	m_duplicate = new QPushButton{_("Duplicate"), this};
	m_rename = new QPushButton{_("Rename"), this};
	m_remove = new QPushButton{_("Delete"), this};

	m_applyAtStartup = new QCheckBox{_("Apply active profile when the system starts"), this};
	m_applyAtStartup->setToolTip(
	    _("The daemon applies the active profile at boot, before anyone logs in. "
	      "Changing this requires authorization."));

	m_status = new QLabel{this};
	m_status->setWordWrap(true);

	connect(m_profileView, &QListWidget::currentRowChanged, this, [this] { updateButtons(); });

	connect(m_activate, &QPushButton::clicked, this,
	    [this] { runProfileCall("activate", {selectedProfile()}, true); });

	connect(add, &QPushButton::clicked, this, [this] {
		bool ok = false;
		auto name = QInputDialog::getText(this, _("New profile"), _("Name:"),
		    QLineEdit::Normal, QString{}, &ok);
		if (ok && !name.isEmpty())
			runProfileCall("create", {name, m_active});
	});

	connect(m_duplicate, &QPushButton::clicked, this, [this] {
		bool ok = false;
		auto from = selectedProfile();
		auto name = QInputDialog::getText(this, _("Duplicate profile"), _("Name:"),
		    QLineEdit::Normal, from + " copy", &ok);
		if (ok && !name.isEmpty())
			runProfileCall("create", {name, from});
	});

	connect(m_rename, &QPushButton::clicked, this, [this] {
		bool ok = false;
		auto from = selectedProfile();
		auto name = QInputDialog::getText(
		    this, _("Rename profile"), _("Name:"), QLineEdit::Normal, from, &ok);
		if (ok && !name.isEmpty() && name != from)
			runProfileCall("rename", {from, name});
	});

	connect(m_remove, &QPushButton::clicked, this, [this] {
		auto name = selectedProfile();
		auto answer = QMessageBox::question(this, "TuxClocker",
		    QString{_("Delete profile \"%1\"?")}.arg(name));
		if (answer == QMessageBox::Yes)
			// Removing the active profile activates Default
			runProfileCall("remove", {name}, name == m_active);
	});

	connect(m_applyAtStartup, &QCheckBox::clicked, this, [this](bool on) {
		ProfilesClient::call(this, "setApplyAtStartup", {on}, [this](QString error) {
			if (!error.isEmpty())
				m_status->setText(error);
			// Show what the daemon thinks
			refresh();
		});
	});

	m_useTrayIcon = new QCheckBox{_("Use tray icon"), this};
	m_useTrayIcon->setToolTip(
	    _("Enabling this hides TuxClocker into the tray instead of exiting "
	      "when closing the window."));
	m_useTrayIcon->setChecked(readSettings().useTrayIcon);

	auto cancelButton = new QPushButton{_("Back"), this};
	connect(cancelButton, &QPushButton::released, this, &Settings::cancelled);

	auto saveButton = new QPushButton{_("Save"), this};
	connect(saveButton, &QPushButton::released, this, [=] {
		SettingsData data{.useTrayIcon = m_useTrayIcon->isChecked()};
		writeSettings(data);
		Globals::g_settingsData = data;
		emit settingsSaved(data);
	});

	layout->addWidget(label, 0, 0, 1, 3, Qt::AlignLeft | Qt::AlignTop);
	layout->addWidget(profileLabel, 1, 0, 1, 3);
	layout->addWidget(m_profileView, 2, 0, 5, 2);
	layout->addWidget(m_activate, 2, 2);
	layout->addWidget(add, 3, 2);
	layout->addWidget(m_duplicate, 4, 2);
	layout->addWidget(m_rename, 5, 2);
	layout->addWidget(m_remove, 6, 2);
	layout->addWidget(m_applyAtStartup, 7, 0, 1, 3, Qt::AlignLeft);
	layout->addWidget(m_useTrayIcon, 8, 0, 1, 3, Qt::AlignLeft);
	layout->addWidget(m_status, 9, 0, 1, 3);
	layout->addWidget(cancelButton, 10, 0, 1, 1, Qt::AlignBottom);
	layout->addWidget(saveButton, 10, 1, 1, 2, Qt::AlignBottom);

	updateButtons();
	refresh();
}

QString Settings::selectedProfile() const {
	auto item = m_profileView->currentItem();
	return item ? item->data(Qt::UserRole).toString() : QString{};
}

void Settings::updateButtons() {
	auto name = selectedProfile();
	bool any = !name.isEmpty();
	m_activate->setEnabled(any && name != m_active);
	m_duplicate->setEnabled(any);
	// The daemon keeps Default around
	m_rename->setEnabled(any && name != defaultProfile);
	m_remove->setEnabled(any && name != defaultProfile);
}

void Settings::refresh() {
	ProfilesClient::fetch(this, [this](auto state, QString error) {
		if (!state.has_value()) {
			m_status->setText(error);
			return;
		}
		auto selected = selectedProfile();
		m_active = state->active;
		m_profileView->clear();
		for (auto &name : state->profiles) {
			auto text = (name == m_active) ? QString{_("%1 (active)")}.arg(name) : name;
			auto item = new QListWidgetItem{text};
			item->setData(Qt::UserRole, name);
			if (name == m_active) {
				auto font = item->font();
				font.setBold(true);
				item->setFont(font);
			}
			m_profileView->addItem(item);
			if (name == (selected.isEmpty() ? m_active : selected))
				m_profileView->setCurrentItem(item);
		}
		m_applyAtStartup->setChecked(state->applyAtStartup);
		updateButtons();
	});
}

void Settings::runProfileCall(const QString &method, const QVariantList &args, bool reload) {
	m_status->clear();
	ProfilesClient::call(this, method, args, [=](QString error) {
		if (!error.isEmpty()) {
			m_status->setText(error);
			return;
		}
		refresh();
		if (reload)
			emit activeProfileChanged();
	});
}

void Settings::writeSettings(SettingsData data) {
	QSettings settings{"tuxclocker"};
	settings.setValue("useTrayIcon", QVariant::fromValue(data.useTrayIcon));
}

SettingsData Settings::readSettings() {
	QSettings s{"tuxclocker"};
	return SettingsData{.useTrayIcon = s.value("useTrayIcon").toBool()};
}
