#include "DeviceBrowser.hpp"
#include "AssignableItemData.hpp"
#include "qnamespace.h"

#include <Globals.hpp>
#include <libintl.h>
#include <MainWindow.hpp>
#include <patterns.hpp>
#include <QSplitter>
#include <QStackedWidget>
#include <QToolButton>
#include <QVariant>
#include <Settings.hpp>
#include <Utils.hpp>

#define _(String) gettext(String)

using namespace mpark::patterns;
using namespace TuxClocker::Device;

Q_DECLARE_METATYPE(AssignableItemData)
Q_DECLARE_METATYPE(AssignableProxy *)

DeviceBrowser::DeviceBrowser(DeviceModel &model, QWidget *parent)
    : QWidget(parent), m_deviceModel(model) {
	m_layout = new QGridLayout(this);
	m_proxyModel = new DeviceProxyModel(model, this);
	m_treeView = new DeviceTreeView;
	m_treeView->setModel(m_proxyModel);

	m_flagLabel = new QLabel(_("Showing:"));
	m_apply = new QPushButton(_("Apply changes"));
	m_discard = new QPushButton(_("Discard"));
	m_discard->setToolTip(_("Forget the changes that haven't been applied"));
	updatePending();

	m_flagEditor = new FlagEditor(
	    QList({std::tuple(QString(_("Assignables")), DeviceModel::assignableIcon(),
			 DeviceModel::Assignable),
		std::tuple(QString(_("Dynamic Values")), DeviceModel::dynamicReadableIcon(),
		    DeviceModel::DynamicReadable),
		std::tuple(QString(_("Static Values")), DeviceModel::staticReadableIcon(),
		    DeviceModel::StaticReadable)}),
	    this);

	connect(m_apply, &QPushButton::pressed, &m_deviceModel, &DeviceModel::applyChanges);
	connect(m_discard, &QPushButton::pressed, &m_deviceModel, &DeviceModel::discardChanges);
	// Also fires for check state changes, which is what makes a change pending
	connect(&m_deviceModel, &QAbstractItemModel::dataChanged, this,
	    [this](const QModelIndex &, const QModelIndex &, const QList<int> &roles) {
		    if (roles.isEmpty() || roles.contains(Qt::CheckStateRole))
			    updatePending();
	    });

	m_flagEditor->setFlags(DeviceModel::AllInterfaces);

	m_flagEditor->flagsChanged.connect([=](auto flags) { m_proxyModel->setFlags(flags); });

	m_settings = nullptr;

	auto icon = QIcon{":/settings.svg"};
	auto toolButton = new QToolButton{this};
	toolButton->setIcon(icon);

	connect(toolButton, &QToolButton::released, [=] {
		if (!m_settings) {
			m_settings = new Settings{this};
			Globals::g_mainStack->addWidget(m_settings);

			connect(m_settings, &Settings::cancelled,
			    [=] { Globals::g_mainStack->setCurrentWidget(this); });

			connect(m_settings, &Settings::settingsSaved, [=](auto data) {
				Globals::g_mainStack->setCurrentWidget(this);
				Globals::g_mainWindow->setTrayIconEnabled(data.useTrayIcon);
			});

			// The profile's values are in the daemon, so just ask for them again
			connect(m_settings, &Settings::activeProfileChanged, [=] {
				Globals::g_mainStack->setCurrentWidget(this);
				Globals::g_mainWindow->reload();
			});
		}
		m_settings->refresh();
		Globals::g_mainStack->setCurrentWidget(m_settings);
	});

	m_layout->addWidget(toolButton, 0, 0);

	m_layout->addWidget(m_flagLabel, 0, 1, 1, 1, Qt::AlignRight);
	m_layout->addWidget(m_flagEditor, 0, 2);

	m_history = new HistoryChartView;
	m_history->hide();
	connect(m_history, &HistoryChartView::closeRequested, [this] {
		m_history->stop();
		m_history->hide();
	});
	connect(m_treeView->selectionModel(), &QItemSelectionModel::selectionChanged, this,
	    [this] { updateHistory(); });

	auto splitter = new QSplitter{Qt::Vertical};
	splitter->addWidget(m_treeView);
	splitter->addWidget(m_history);
	splitter->setStretchFactor(0, 3);
	splitter->setStretchFactor(1, 2);
	splitter->setChildrenCollapsible(false);
	m_layout->addWidget(splitter, 1, 0, 1, 3);
	m_layout->addWidget(m_discard, 2, 0, 1, 1);
	m_layout->addWidget(m_apply, 2, 1, 1, 2);

	setLayout(m_layout);
}

void DeviceBrowser::updateHistory() {
	QList<HistoryChartView::Entry> entries;
	for (auto &index : m_treeView->selectionModel()->selectedIndexes()) {
		if (index.column() != DeviceModel::NameColumn)
			continue;
		auto proxyV = index.siblingAtColumn(DeviceModel::InterfaceColumn)
				  .data(DeviceModel::DynamicReadableProxyRole);
		if (!proxyV.isValid())
			continue;
		auto proxy = qvariant_cast<DynamicReadableProxy *>(proxyV);
		if (!proxy)
			continue;
		// The same sensor name repeats across devices, so prefix the parent's
		auto name = index.data(Qt::DisplayRole).toString();
		auto parentName = index.parent().data(Qt::DisplayRole).toString();
		entries.append({proxy, parentName.isEmpty() ? name : parentName + " / " + name});
	}
	// Selecting something that isn't plottable, or clicking the chart (which makes the tree
	// drop its selection), shouldn't make the graph disappear
	if (entries.isEmpty())
		return;
	m_history->setEntries(entries);
	m_history->show();
}

void DeviceBrowser::updatePending() {
	auto count = m_deviceModel.pendingCount();
	m_apply->setText(count > 0 ? QString{_("Apply changes (%1)")}.arg(count)
				   : QString{_("Apply changes")});
	m_apply->setEnabled(count > 0);
	m_discard->setEnabled(count > 0);
}
