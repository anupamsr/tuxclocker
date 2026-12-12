#pragma once

#include <QMainWindow>

class DeviceModel;
class QLabel;
class QPushButton;
class QStackedWidget;
class QSystemTrayIcon;
class QJsonObject;

class MainWindow : public QMainWindow {
public:
	explicit MainWindow(QWidget *parent = nullptr);
	void setTrayIconEnabled(bool enable);
	// Fetches the device tree from the daemon again and rebuilds everything
	void reload();
protected:
	virtual void closeEvent(QCloseEvent *event);
private:
	QMenu *createTrayMenu();
	void restoreGeometryFromCache(QWidget *widget);
	void saveStateToCache();
	void restoreWindow();
	void showStatus(const QString &text, bool canRetry);
	void build(const QJsonObject &tree);
	QSystemTrayIcon *m_trayIcon;
	QStackedWidget *m_stack;
	QWidget *m_statusPage;
	QLabel *m_statusLabel;
	QPushButton *m_retryButton;
	DeviceModel *m_model = nullptr;
	bool m_migrationTried = false;
	bool m_startMinimized = false;

	Q_OBJECT
};
