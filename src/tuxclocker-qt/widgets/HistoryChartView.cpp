#include "HistoryChartView.hpp"

#include <algorithm>
#include <libintl.h>
#include <limits>
#include <QDateTime>
#include <QLabel>
#include <QMap>
#include <QPushButton>

#define _(String) gettext(String)

HistoryChartView::HistoryChartView(QWidget *parent) : QWidget(parent) {
	auto layout = new QVBoxLayout{this};
	layout->setContentsMargins(0, 0, 0, 0);

	auto header = new QHBoxLayout;
	header->addWidget(new QLabel{_("History")});
	header->addStretch();
	auto close = new QPushButton{_("Close")};
	connect(close, &QPushButton::clicked, this, &HistoryChartView::closeRequested);
	header->addWidget(close);
	layout->addLayout(header);

	m_chartLayout = new QVBoxLayout;
	layout->addLayout(m_chartLayout);

	connect(&m_timer, &QTimer::timeout, this, &HistoryChartView::refresh);
}

HistoryChartView::~HistoryChartView() { setHeld(false); }

void HistoryChartView::setHeld(bool on) {
	// Keep the poller running for as long as there's something to plot
	if (on == m_held)
		return;
	m_held = on;
	ReadablePoller::instance().hold(on);
}

void HistoryChartView::stop() {
	m_timer.stop();
	setHeld(false);
}

void HistoryChartView::setEntries(const QList<Entry> &entries) {
	for (auto &plot : m_plots) {
		m_chartLayout->removeWidget(plot.view);
		plot.view->deleteLater();
	}
	m_plots.clear();

	QMap<QString, QList<Entry>> byUnit;
	for (auto &entry : entries)
		if (entry.proxy)
			byUnit[entry.proxy->unit().value_or(QString{})].append(entry);

	for (auto it = byUnit.begin(); it != byUnit.end(); ++it) {
		auto chart = new QChart;
		auto xAxis = new QValueAxis;
		auto yAxis = new QValueAxis;
		xAxis->setTitleText(_("Seconds ago"));
		xAxis->setLabelFormat("%d");
		yAxis->setTitleText(it.key());
		chart->addAxis(xAxis, Qt::AlignBottom);
		chart->addAxis(yAxis, Qt::AlignLeft);
		chart->legend()->setAlignment(Qt::AlignRight);

		Plot plot{new QChartView{chart}, xAxis, yAxis, {}};
		plot.view->setRenderHint(QPainter::Antialiasing);
		plot.view->setMinimumHeight(150);
		for (auto &entry : it.value()) {
			auto series = new QLineSeries;
			series->setName(entry.name);
			chart->addSeries(series);
			series->attachAxis(xAxis);
			series->attachAxis(yAxis);
			plot.series.append({entry, series});
		}
		m_chartLayout->addWidget(plot.view);
		m_plots.append(plot);
	}

	if (m_plots.isEmpty()) {
		stop();
		return;
	}
	setHeld(true);
	refresh();
	m_timer.start(1000);
}

void HistoryChartView::refresh() {
	auto now = QDateTime::currentMSecsSinceEpoch();

	for (auto &plot : m_plots) {
		double minY = std::numeric_limits<double>::max();
		double maxY = std::numeric_limits<double>::lowest();
		double oldest = 0;

		for (auto &[entry, series] : plot.series) {
			// The proxy goes away when the model is rebuilt
			if (!entry.proxy) {
				series->clear();
				continue;
			}
			QList<QPointF> points;
			for (auto &sample : entry.proxy->history()) {
				auto x = (sample.msecs - now) / 1000.0;
				if (x < -m_windowSecs)
					continue;
				points.append({x, sample.value});
				minY = std::min(minY, sample.value);
				maxY = std::max(maxY, sample.value);
				oldest = std::min(oldest, x);
			}
			series->replace(points);
		}

		// Show at least ten seconds so the first samples aren't stretched over the plot
		plot.xAxis->setRange(std::min(oldest, -10.0), 0);
		if (minY <= maxY) {
			// Pad so a flat line isn't glued to the edge
			auto pad = std::max((maxY - minY) * 0.1, 1.0);
			plot.yAxis->setRange(minY - pad, maxY + pad);
		}
	}
}
