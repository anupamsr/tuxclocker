#pragma once

#include <DeviceTreeView.hpp>
#include <DeviceModel.hpp>
#include <DeviceProxyModel.hpp>
#include <FlagEditor.hpp>
#include <FunctionEditor.hpp>
#include <HistoryChartView.hpp>
#include <QDebug>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QWidget>

class Settings;


// Class for viewing/editing the main tuxclocker tree
class DeviceBrowser : public QWidget {
public:
	DeviceBrowser(DeviceModel &model, QWidget *parent = nullptr);
private:
	void updatePending();
	void updateHistory();

	DeviceModel &m_deviceModel;
	DeviceProxyModel *m_proxyModel;
	DeviceTreeView *m_treeView;
	HistoryChartView *m_history;
	FlagEditor<DeviceModel::InterfaceFlag> *m_flagEditor;
	QLabel *m_flagLabel;
	QPushButton *m_apply, *m_discard;
	QGridLayout *m_layout;
	Settings *m_settings;
};
