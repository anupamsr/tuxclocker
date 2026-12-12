#include "MainWindow.hpp"

#include <DeviceBrowser.hpp>
#include <DeviceModel.hpp>
#include <DeviceModelDelegate.hpp>
#include <libintl.h>
#include <QDBusConnection>
#include <Migration.hpp>
#include <QDBusInterface>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QStatusBar>
#include <QVBoxLayout>
#include <QDebug>
#include <QMessageBox>
#include <QSettings>
#include <QTimer>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QString>
#include <QSystemTrayIcon>
#include <DeviceModelDelegate.hpp>
#include <Globals.hpp>
#include <Tree.hpp>
#include <Utils.hpp>

#define _(String) gettext(String)

DeviceModel *Globals::g_deviceModel;
MainWindow *Globals::g_mainWindow;
QStackedWidget *Globals::g_mainStack;
QWidget *Globals::g_deviceBrowser;
SettingsData Globals::g_settingsData;

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
	restoreGeometryFromCache(this);

	setWindowIcon(QIcon{":/tuxclocker-logo.svg"});
	setWindowTitle("TuxClocker");

	m_stack = new QStackedWidget(this);
	setCentralWidget(m_stack);

	// Shown while waiting for the daemon, or if it can't be reached
	m_statusPage = new QWidget;
	auto statusLayout = new QVBoxLayout{m_statusPage};
	m_statusLabel = new QLabel;
	m_statusLabel->setWordWrap(true);
	m_statusLabel->setAlignment(Qt::AlignCenter);
	m_retryButton = new QPushButton{_("Retry")};
	statusLayout->addStretch();
	statusLayout->addWidget(m_statusLabel);
	statusLayout->addWidget(m_retryButton, 0, Qt::AlignHCenter);
	statusLayout->addStretch();
	m_stack->addWidget(m_statusPage);
	connect(m_retryButton, &QPushButton::clicked, this, &MainWindow::reload);

	Globals::g_mainStack = m_stack;
	Globals::g_settingsData = Settings::readSettings();
	Globals::g_mainWindow = this;

	// Enable tray icon when enabled in settings
	m_trayIcon = nullptr;
	setTrayIconEnabled(Globals::g_settingsData.useTrayIcon);

	reload();

	if (m_startMinimized) {
		QTimer::singleShot(0, this, [this]() {
			if (m_trayIcon)
				hide();
			else
				showMinimized();
		});
	}
}

void MainWindow::showStatus(const QString &text, bool canRetry) {
	m_statusLabel->setText(text);
	m_retryButton->setVisible(canRetry);
	m_stack->setCurrentWidget(m_statusPage);
}

void MainWindow::reload() {
	showStatus(_("Connecting to the TuxClocker daemon..."), false);

	// Throw away everything built from the previous tree. Deleting later, since this can be
	// called from the widgets that are going away
	Globals::g_deviceModel = nullptr;
	Globals::g_deviceBrowser = nullptr;
	Globals::g_functionEditor = nullptr;
	while (m_stack->count() > 1) {
		auto widget = m_stack->widget(1);
		m_stack->removeWidget(widget);
		widget->deleteLater();
	}
	if (m_model) {
		m_model->deleteLater();
		m_model = nullptr;
	}

	QDBusInterface tuxclockerd("org.tuxclocker", "/", "org.tuxclocker", QDBusConnection::systemBus());
	auto watcher = new QDBusPendingCallWatcher{tuxclockerd.asyncCall("deviceTree")};

	connect(watcher, &QDBusPendingCallWatcher::finished, this,
	    [this](QDBusPendingCallWatcher *call) {
		    call->deleteLater();
		    QDBusPendingReply<QString> reply = *call;

		    if (!reply.isValid()) {
			    showStatus(QString{_("Couldn't connect to TuxClocker daemon: %1")}.arg(
					   reply.error().message()),
				true);
			    return;
		    }
		    auto doc = QJsonDocument::fromJson(reply.value().toUtf8());
		    if (!doc.isObject()) {
			    showStatus(_("The daemon sent a device tree that couldn't be read"), true);
			    return;
		    }
		    build(doc.object());
	    });
}

void MainWindow::build(const QJsonObject &tree) {
	m_model = new DeviceModel(tree["nodes"].toArray(), tree["activeProfile"].toString());
	connect(m_model, &DeviceModel::errorOccurred, this,
	    [this](QString text) { statusBar()->showMessage(text, 15000); });

	auto browser = new DeviceBrowser(*m_model);
	m_stack->addWidget(browser);
	m_stack->setCurrentWidget(browser);

	Globals::g_deviceBrowser = browser;
	Globals::g_deviceModel = m_model;

	// Don't wait for the timer to show the first values
	ReadablePoller::instance().pollNow();

	// Profiles and factory values from before the daemon kept them
	if (!m_migrationTried && Migration::needed()) {
		m_migrationTried = true;
		Migration::run(this, [this](bool ok, QString error) {
			if (ok) {
				statusBar()->showMessage(
				    _("Imported your old profiles to the daemon"), 15000);
				reload();
			} else
				statusBar()->showMessage(
				    QString{_("Couldn't import your old profiles: %1")}.arg(error),
				    30000);
		});
	}
}

void MainWindow::setTrayIconEnabled(bool enable) {
	if (enable) {
		if (!m_trayIcon) {
			// This seems to make the main window not close during closeEvent
			m_trayIcon = new QSystemTrayIcon{this};
			m_trayIcon->setIcon(QIcon{QPixmap{":/tuxclocker-logo.svg"}});
			m_trayIcon->setToolTip("TuxClocker");
			m_trayIcon->setContextMenu(createTrayMenu());
			m_trayIcon->show();
			connect(m_trayIcon, &QSystemTrayIcon::activated, this,
			    [this](QSystemTrayIcon::ActivationReason reason) {
				if (reason == QSystemTrayIcon::Trigger ||
				    reason == QSystemTrayIcon::DoubleClick)
					restoreWindow();
			    });
		}
		return;
	}
	// Remove tray icon
	if (m_trayIcon) {
		delete m_trayIcon;
		m_trayIcon = nullptr;
	}
}

QMenu *MainWindow::createTrayMenu() {
	auto menu = new QMenu{this};

	auto show = new QAction{_("&Show TuxClocker"), this};
	connect(show, &QAction::triggered, this, &MainWindow::restoreWindow);
	menu->addAction(show);

	auto hide = new QAction{_("&Hide TuxClocker"), this};
	connect(hide, &QAction::triggered, this, &MainWindow::hide);
	menu->addAction(hide);

	auto quit = new QAction{_("&Quit"), this};
	connect(quit, &QAction::triggered, this, [this]() {
		saveStateToCache();
		QApplication::quit();
	});
	menu->addAction(quit);

	return menu;
}

void MainWindow::restoreGeometryFromCache(QWidget *widget) {
	auto cacheFilePath = Utils::cacheFilePath();

	QSettings settings{cacheFilePath, QSettings::NativeFormat};
	widget->restoreGeometry(settings.value("geometry").toByteArray());
	m_startMinimized = settings.value("minimized", false).toBool();
}

void MainWindow::closeEvent(QCloseEvent *event) {
	// if the tray icon is active, hide the application instead of closing it
	if (m_trayIcon && m_trayIcon->isVisible()) {
		auto cacheFilePath = Utils::cacheFilePath();
		QSettings settings{cacheFilePath, QSettings::NativeFormat};
		if (!settings.value("trayCloseNoticeShown", false).toBool()) {
			QMessageBox::information(this, tr("TuxClocker"),
			    tr("TuxClocker will continue to run "
			       "in the background. To completely "
			       "exit the application, choose <b><u>Q</u>uit</b> "
			       "from the system tray icon"));
			settings.setValue("trayCloseNoticeShown", true);
		}
		hide();
		event->ignore();
		return;
	}

	saveStateToCache();
	QWidget::closeEvent(event);
}

void MainWindow::restoreWindow() {
	setWindowState((windowState() & ~Qt::WindowMinimized));
	showNormal();
}

void MainWindow::saveStateToCache() {
	// Save window geometry to user cache dir (XDG_CACHE_HOME on Linux)
	auto cacheFilePath = Utils::cacheFilePath();

	QSettings settings{cacheFilePath, QSettings::NativeFormat};
	settings.setValue("geometry", saveGeometry());
	settings.setValue("minimized", isMinimized() || isHidden());
}
