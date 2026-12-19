#pragma once

#include <DynamicReadableProxy.hpp>
#include <QChart>
#include <QChartView>
#include <QLineSeries>
#include <QList>
#include <QPointer>
#include <QTimer>
#include <QValueAxis>
#include <QVBoxLayout>
#include <QWidget>

// Plots the recorded history of dynamic readables, one chart per unit so that
// eg. temperatures and fan speeds don't share an axis
class HistoryChartView : public QWidget {
	Q_OBJECT
public:
	struct Entry {
		QPointer<DynamicReadableProxy> proxy;
		QString name;
	};

	HistoryChartView(QWidget *parent = nullptr);
	~HistoryChartView();
	// Replaces what is plotted
	void setEntries(const QList<Entry> &entries);
	// Stops redrawing and polling
	void stop();
signals:
	// The user pressed the close button
	void closeRequested();
private:
	struct Plot {
		QChartView *view;
		QValueAxis *xAxis;
		QValueAxis *yAxis;
		QList<std::pair<Entry, QLineSeries *>> series;
	};

	void refresh();
	void setHeld(bool);

	// How much history is shown at most
	static constexpr int m_windowSecs = 300;

	QVBoxLayout *m_chartLayout;
	QList<Plot> m_plots;
	QTimer m_timer;
	bool m_held = false;
};
