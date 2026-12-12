#pragma once

/* Widget for editing the function for an assignable.
   Possible options, where y = value of assignable, t = time,
   x = value of readable, n = static value set in model editor:
   - y = n
   - y = f(x)
   - y = f(t)
*/

#include "DynamicReadableProxy.hpp"
#include <CurveSpec.hpp>
#include <AssignableProxy.hpp>
#include <boost/signals2.hpp>
#include <DeviceProxyModel.hpp>
#include <DragChartView.hpp>
#include <libintl.h>
#include <NodeSelector.hpp>
#include <patterns.hpp>
#include <QAbstractItemView>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QTableWidget>
#include <QDebug>
#include <QHeaderView>
#include <QGridLayout>
#include <QLabel>
#include <QModelIndex>
#include <QPushButton>
#include <QTimer>
#include <QTreeView>
#include <QWidget>

#define _(String) gettext(String)

// Delet this
namespace p = mpark::patterns;

Q_DECLARE_METATYPE(DynamicReadableProxy *)

// TODO: make constructor of the type data Editor a = Maybe (Range a)
class FunctionEditor : public QWidget {
public:
	FunctionEditor(DeviceModel &model, QWidget *parent = nullptr);
	// Somehow existing points disappear somewhere in these two?
	void setRangeInfo(TuxClocker::Device::RangeInfo rangeInfo) {
		// HACK: points get deleted somwhere when requesting editor
		// for another node, but DragChartView::pointsChanged doesn't fire -_-
		emit canApplyChanged(false);

		p::match(rangeInfo)(
		    p::pattern(p::as<TuxClocker::Device::Range<double>>(p::arg)) =
			[this](auto dr) { m_dragView->setRange(0, 100, dr.min, dr.max); },
		    p::pattern(p::as<TuxClocker::Device::Range<int>>(p::arg)) =
			[this](auto ir) { m_dragView->setRange(0, 100, ir.min, ir.max); });

		m_applyButton->setToolTip(disabledReason());
		m_rangeInfo = rangeInfo;
	}
	// Show an existing curve and select the readable it's connected to
	void setConnectionData(std::optional<TuxClocker::CurveSpec>);
	void setAssignableText(QString name, std::optional<QString> unit) {
		m_dependableLabel->setText(QString{_("Connecting %1 with:")}.arg(name));
		m_dragView->yAxis().setTitleText(name);

		if (!unit.has_value())
			m_dragView->yAxis().setTitleText(name);
		else {
			auto text = QString{"%1 (%2)"}.arg(name, *unit);
			m_dragView->yAxis().setTitleText(text);
		}
	}

signals:
	void cancelled();
	void curveChanged(TuxClocker::CurveSpec);
private:
	Q_OBJECT

	TuxClocker::Device::RangeInfo m_rangeInfo;
	DeviceModel &m_model;
	DeviceProxyModel m_proxyModel;
	DragChartView *m_dragView;
	QComboBox *m_functionComboBox;
	NodeSelector *m_dependableReadableComboBox;
	QGridLayout *m_layout;
	QLabel *m_dependableLabel;
	std::optional<QModelIndex> m_latestNodeIndex;
	QPushButton *m_applyButton, *m_cancelButton;
	// Used to determine if DeviceTreeView selection should be cleared
	bool m_active;

	void selectReadable(const QModelIndex &proxyIndex);
	void clearReadable();
	// Keep the table and the chart showing the same points
	void pointsToTable(const QVector<QPointF> &points);
	void tableToPoints();
	void applyXRange(std::optional<QString> unit, std::optional<double> reading);
	void connectMarker(DynamicReadableProxy *proxy);

	QComboBox *m_interpCombo;
	QDoubleSpinBox *m_hysteresisBox;
	QTableWidget *m_table;
	QPushButton *m_addPoint, *m_removePoint;
	bool m_syncing = false;
	// Keeps the poller running while the editor is shown, for the live marker
	bool m_held = false;
	QMetaObject::Connection m_markerConnection;
	DynamicReadableProxy *m_markerProxy = nullptr;
	// Not editable here, but kept when editing an existing curve
	TuxClocker::CurveSpec m_specBase;

protected:
	void showEvent(QShowEvent *) override;
	void hideEvent(QHideEvent *) override;
private:

	QString disabledReason() {
		QString reason;

		if (!m_latestNodeIndex.has_value())
			reason.append(_("A node to connect with needs to be selected"));
		if (m_dragView->vector().length() < 2) {
			if (!reason.isEmpty())
				reason.append('\n');
			reason.append(_("At least two points need to be placed"));
		}
		return reason;
	}
signals:
	void canApplyChanged(bool);
};
