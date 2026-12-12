#include "FunctionEditor.hpp"

#include <algorithm>
#include <cmath>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <DeviceProxyModel.hpp>
#include <Globals.hpp>
#include <QHeaderView>
#include <QShowEvent>

QWidget *Globals::g_functionEditor;

FunctionEditor::FunctionEditor(DeviceModel &model, QWidget *parent)
    : QWidget(parent), m_model(model), m_proxyModel(model) {
	m_latestNodeIndex = std::nullopt;

	m_proxyModel.setDisableFiltered(true);
	m_proxyModel.setFlags(DeviceModel::DynamicReadable);
	m_proxyModel.setShowIcons(false);

	m_layout = new QGridLayout(this);
	m_dependableReadableComboBox = new NodeSelector{this};

	// Tree view for device tree
	auto treeView = new QTreeView{this};
	m_dependableReadableComboBox->setModel(&m_proxyModel);
	m_dependableReadableComboBox->setView(treeView);
	treeView->expandAll();
	// Try not to cut off node names
	treeView->header()->setSectionResizeMode(QHeaderView::ResizeToContents);

	m_dependableLabel = new QLabel;
	m_layout->addWidget(m_dependableLabel, 0, 0, 1, 2);
	m_layout->addWidget(m_dependableReadableComboBox, 1, 0, 1, 2);
	m_dragView = new DragChartView;

	// m_dragView->setRange(0, 100, 0, 100);
	m_layout->addWidget(m_dragView, 2, 0, 1, 2);

	// Point table next to the chart
	m_table = new QTableWidget{0, 2, this};
	m_table->setHorizontalHeaderLabels({_("Input"), _("Output")});
	m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	m_table->setMaximumWidth(220);
	m_addPoint = new QPushButton{_("Add point")};
	m_removePoint = new QPushButton{_("Remove point")};
	auto tableLayout = new QVBoxLayout;
	tableLayout->addWidget(m_table);
	tableLayout->addWidget(m_addPoint);
	tableLayout->addWidget(m_removePoint);
	m_layout->addLayout(tableLayout, 2, 2, 1, 1);

	m_interpCombo = new QComboBox{this};
	m_interpCombo->addItem(_("Linear"), QVariant::fromValue(int(TuxClocker::Interpolation::Linear)));
	m_interpCombo->addItem(_("Smooth"), QVariant::fromValue(int(TuxClocker::Interpolation::Monotone)));
	m_interpCombo->setToolTip(
	    _("Smooth curves never overshoot the points, so the output stays between neighbouring points"));
	m_hysteresisBox = new QDoubleSpinBox{this};
	m_hysteresisBox->setRange(0, 10);
	m_hysteresisBox->setSingleStep(0.5);
	m_hysteresisBox->setValue(m_specBase.hysteresis);
	m_hysteresisBox->setToolTip(
	    _("The output is only lowered after the input has dropped this much, which stops "
	      "fans from oscillating"));
	auto optionLayout = new QHBoxLayout;
	optionLayout->addWidget(new QLabel{_("Curve:")});
	optionLayout->addWidget(m_interpCombo);
	optionLayout->addWidget(new QLabel{_("Hysteresis:")});
	optionLayout->addWidget(m_hysteresisBox);
	optionLayout->addStretch();
	m_layout->addLayout(optionLayout, 3, 0, 1, 3);

	connect(m_interpCombo, &QComboBox::currentIndexChanged, this, [this] {
		m_dragView->setInterpolation(
		    TuxClocker::Interpolation(m_interpCombo->currentData().toInt()));
	});

	connect(m_table, &QTableWidget::cellChanged, this, [this](int, int) { tableToPoints(); });
	connect(m_addPoint, &QPushButton::clicked, this, [this] {
		auto points = m_dragView->vector();
		QPointF next = points.isEmpty() ? QPointF{40, 40} : points.last() + QPointF{5, 0};
		// Stay inside the chart
		next.setX(std::min(next.x(), m_dragView->xAxis().max()));
		m_dragView->setVector(points << next);
	});
	connect(m_removePoint, &QPushButton::clicked, this, [this] {
		auto row = m_table->currentRow();
		if (row < 0)
			return;
		auto points = m_dragView->vector();
		std::stable_sort(points.begin(), points.end(),
		    [](auto &a, auto &b) { return a.x() < b.x(); });
		if (row < points.size())
			points.remove(row);
		m_dragView->setVector(points);
	});

	m_applyButton = new QPushButton(_("Apply"));
	// No connection to apply at first
	m_applyButton->setEnabled(false);
	m_cancelButton = new QPushButton(_("Cancel"));
	m_layout->addWidget(m_cancelButton, 4, 0, 1, 1);
	m_layout->addWidget(m_applyButton, 4, 1, 1, 2);

	m_applyButton->setToolTip(disabledReason());

	connect(m_dragView, &DragChartView::pointsChanged, [=](auto points) {
		pointsToTable(points);
		if (points.length() > 1 && m_latestNodeIndex.has_value())
			emit canApplyChanged(true);
		else {
			emit canApplyChanged(false);
			m_applyButton->setToolTip(disabledReason());
		}
	});

	connect(m_cancelButton, &QPushButton::clicked, this, &FunctionEditor::cancelled);

	connect(this, &FunctionEditor::canApplyChanged, [=](bool canApply) {
		if (canApply)
			m_applyButton->setToolTip("");
		m_applyButton->setEnabled(canApply);
	});

	connect(m_applyButton, &QPushButton::clicked, [this] {
		auto index = m_latestNodeIndex.value();
		auto proxy = index.data(DeviceModel::DynamicReadableProxyRole)
				 .value<DynamicReadableProxy *>();
		if (!proxy)
			return;
		auto points = m_dragView->vector();
		if (points.length() < 2)
			return;

		auto spec = m_specBase;
		spec.inputPath = proxy->dbusPath();
		spec.interpolation = TuxClocker::Interpolation(m_interpCombo->currentData().toInt());
		spec.hysteresis = m_hysteresisBox->value();
		spec.points.clear();
		for (auto &point : points)
			spec.points.push_back({point.x(), point.y()});
		emit curveChanged(spec);
		this->close();
	});

	m_dependableReadableComboBox->indexChanged.connect(
	    [this](QModelIndex &index) { selectReadable(index); });

	setLayout(m_layout);

	Globals::g_functionEditor = this;
}

void FunctionEditor::setConnectionData(std::optional<TuxClocker::CurveSpec> data) {
	// Editor is shared between assignables: drop the previous readable first,
	// so Apply can't connect to something the user didn't choose
	clearReadable();

	// Defaults for a new curve; an existing one keeps its own
	m_specBase = TuxClocker::CurveSpec{};
	if (data.has_value())
		m_specBase = *data;
	m_interpCombo->setCurrentIndex(
	    m_specBase.interpolation == TuxClocker::Interpolation::Monotone ? 1 : 0);
	m_hysteresisBox->setValue(m_specBase.hysteresis);

	if (!data.has_value() || data->points.size() < 2) {
		m_dragView->setVector({});
		return;
	}

	// Make sure all points are visible
	qreal maxX = m_dragView->xAxis().max();
	QVector<QPointF> points;
	for (auto &point : data->points) {
		maxX = std::max(maxX, point.x);
		points.append(QPointF{point.x, point.y});
	}
	if (maxX > m_dragView->xAxis().max())
		m_dragView->xAxis().setMax(maxX);

	m_dragView->setVector(points);

	auto matches = m_proxyModel.match(m_proxyModel.index(0, DeviceModel::NameColumn),
	    DeviceModel::NodePathRole, data->inputPath, 1,
	    Qt::MatchExactly | Qt::MatchRecursive);
	// Readable doesn't exist anymore, user needs to select another one
	if (matches.isEmpty())
		return;

	auto index = matches.first();
	// QComboBox can only select items under its root index
	m_dependableReadableComboBox->setRootModelIndex(index.parent());
	m_dependableReadableComboBox->setCurrentIndex(index.row());
	m_dependableReadableComboBox->setRootModelIndex(QModelIndex{});
	selectReadable(index);
}

void FunctionEditor::clearReadable() {
	m_latestNodeIndex = std::nullopt;
	m_dependableReadableComboBox->setCurrentIndex(-1);
	m_dragView->xAxis().setTitleText("");
	emit canApplyChanged(false);
	m_applyButton->setToolTip(disabledReason());
}

void FunctionEditor::selectReadable(const QModelIndex &index) {
	m_latestNodeIndex = index;
	auto nodeName = index.data(Qt::DisplayRole).toString();
	m_dragView->xAxis().setTitleText(nodeName);

	auto dynProxyV = index.data(DeviceModel::DynamicReadableProxyRole);
	if (dynProxyV.isValid()) {
		auto proxy = dynProxyV.value<DynamicReadableProxy *>();
		if (proxy) {
			auto unit = proxy->unit();
			if (unit.has_value()) {
				auto text = QString{"%1 (%2)"}.arg(nodeName, *unit);
				m_dragView->xAxis().setTitleText(text);
			} else
				m_dragView->xAxis().setTitleText(nodeName);
		} else
			m_dragView->xAxis().setTitleText(nodeName);
	} else
		m_dragView->xAxis().setTitleText(nodeName);

	std::optional<QString> unit;
	DynamicReadableProxy *proxy = nullptr;
	if (dynProxyV.isValid())
		proxy = dynProxyV.value<DynamicReadableProxy *>();
	if (proxy)
		unit = proxy->unit();
	applyXRange(unit, proxy ? proxy->lastValue() : std::nullopt);
	connectMarker(proxy);
	m_hysteresisBox->setSuffix(unit.has_value() ? QString{" %1"}.arg(*unit) : QString{});

	if (m_dragView->vector().length() > 1)
		emit canApplyChanged(true);
	else {
		emit canApplyChanged(false);
		m_applyButton->setToolTip(disabledReason());
	}
}

void FunctionEditor::applyXRange(std::optional<QString> unit, std::optional<double> reading) {
	double min = 0, max = m_dragView->xAxis().max();
	if (unit.has_value() && unit->contains("C")) {
		min = 20;
		max = 100;
	} else if (unit.has_value() && unit->contains("%")) {
		max = 100;
	} else if (reading.has_value() && *reading > 0)
		max = std::max(10.0, std::ceil(*reading * 2));

	// Never hide existing points
	for (auto &point : m_dragView->vector()) {
		min = std::min(min, point.x());
		max = std::max(max, point.x());
	}
	m_dragView->xAxis().setRange(min, max);
}

void FunctionEditor::connectMarker(DynamicReadableProxy *proxy) {
	if (m_markerConnection)
		disconnect(m_markerConnection);
	m_markerConnection = {};
	m_markerProxy = proxy;
	m_dragView->setMarkerX(std::nullopt);
	if (!proxy)
		return;

	auto show = [this](std::optional<double> value) { m_dragView->setMarkerX(value); };
	show(proxy->lastValue());
	m_markerConnection = connect(proxy, &DynamicReadableProxy::valueChanged, this,
	    [show, proxy](auto) { show(proxy->lastValue()); });
}

void FunctionEditor::showEvent(QShowEvent *event) {
	if (!m_held) {
		ReadablePoller::instance().hold(true);
		m_held = true;
	}
	QWidget::showEvent(event);
}

void FunctionEditor::hideEvent(QHideEvent *event) {
	if (m_held) {
		ReadablePoller::instance().hold(false);
		m_held = false;
	}
	QWidget::hideEvent(event);
}

void FunctionEditor::pointsToTable(const QVector<QPointF> &points) {
	if (m_syncing)
		return;
	m_syncing = true;
	auto sorted = points;
	std::stable_sort(sorted.begin(), sorted.end(),
	    [](auto &a, auto &b) { return a.x() < b.x(); });
	m_table->setRowCount(sorted.size());
	for (int i = 0; i < sorted.size(); i++) {
		m_table->setItem(i, 0, new QTableWidgetItem{QString::number(sorted[i].x(), 'f', 1)});
		m_table->setItem(i, 1, new QTableWidgetItem{QString::number(sorted[i].y(), 'f', 1)});
	}
	m_syncing = false;
}

void FunctionEditor::tableToPoints() {
	if (m_syncing)
		return;
	QVector<QPointF> points;
	for (int i = 0; i < m_table->rowCount(); i++) {
		auto x = m_table->item(i, 0), y = m_table->item(i, 1);
		if (!x || !y)
			continue;
		bool xOk, yOk;
		auto xv = x->text().toDouble(&xOk), yv = y->text().toDouble(&yOk);
		if (xOk && yOk)
			points.append(QPointF{xv, yv});
	}
	// Chart limits what can be shown
	auto &xa = m_dragView->xAxis();
	for (auto &point : points)
		if (point.x() > xa.max())
			xa.setMax(point.x());
	// The table already shows these, don't rebuild it while it's being edited
	m_syncing = true;
	m_dragView->setVector(points);
	m_syncing = false;
}
