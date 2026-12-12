#include "DeviceModel.hpp"

#include "AssignableProxy.hpp"
#include "DynamicReadableProxy.hpp"
#include <Globals.hpp>
#include <libintl.h>
#include <memory>
#include <QApplication>
#include <QDebug>
#include <QtGlobal>
#include <QStyle>
#include <QVariantAnimation>

#define _(String) gettext(String)

// 'match' is a method in QAbstractItemModel :(
namespace p = mpark::patterns;
using namespace mpark::patterns;
using namespace TuxClocker::Device;

Q_DECLARE_METATYPE(AssignableItemData)
Q_DECLARE_METATYPE(AssignableProxy *)
Q_DECLARE_METATYPE(DynamicReadableProxy *)

static std::optional<QString> optString(const QJsonValue &v) {
	if (v.isString())
		return v.toString();
	return std::nullopt;
}

DeviceModel::DeviceModel(const QJsonArray &nodes, const QString &activeProfile, QObject *parent)
    : QStandardItemModel(parent), m_activeProfile(activeProfile) {
	/* Data storage:
		- Interface column should store assignable info for editors
		- Name colums should store the interface type for filtering */

	setColumnCount(2);

	collectNames(nodes, "");
	addNodes(nodes, invisibleRootItem());
}

void DeviceModel::collectNames(const QJsonArray &nodes, const QString &prefix) {
	for (auto n : nodes) {
		auto node = n.toObject();
		auto name = prefix + node["name"].toString();
		m_names.insert(node["path"].toString(), name);
		collectNames(node["children"].toArray(), name + " / ");
	}
}

void DeviceModel::addNodes(const QJsonArray &nodes, QStandardItem *parent) {
	for (auto n : nodes) {
		auto node = n.toObject();
		auto path = node["path"].toString();
		auto kind = node["kind"].toString();

		QList<QStandardItem *> rowItems;
		auto nameItem = new QStandardItem;
		nameItem->setText(node["name"].toString());
		nameItem->setData(path, NodePathRole);
		rowItems.append(nameItem);

		if (kind == "assignable") {
			auto item = setupAssignable(node, m_names.value(path));
			if (item.has_value()) {
				nameItem->setData(Assignable, InterfaceTypeRole);
				nameItem->setData(assignableIcon(), Qt::DecorationRole);
				rowItems.append(*item);
			}
		} else if (kind == "dynamic") {
			auto item = setupDynReadable(node);
			if (item.has_value()) {
				nameItem->setData(dynamicReadableIcon(), Qt::DecorationRole);
				nameItem->setData(DeviceModel::DynamicReadable, InterfaceTypeRole);
				rowItems.append(*item);
			}
		} else if (kind == "static") {
			auto item = setupStaticReadable(node);
			if (item.has_value()) {
				nameItem->setData(staticReadableIcon(), Qt::DecorationRole);
				nameItem->setData(DeviceModel::StaticReadable, InterfaceTypeRole);
				rowItems.append(*item);
			}
		}
		parent->appendRow(rowItems);

		addNodes(node["children"].toArray(), nameItem);
	}
}

int DeviceModel::pendingCount() const {
	int count = 0;
	for (auto item : m_assignables)
		if (item->isCheckable() && item->checkState() == Qt::Checked)
			count++;
	return count;
}

std::optional<const AssignableProxy *> DeviceModel::assignableProxyFromItem(QStandardItem *item) {
	return (m_assignableProxyHash.contains(item))
		   ? std::optional(m_assignableProxyHash.value(item))
		   : std::nullopt;
}

QString fromAssignmentArgument(AssignmentArgument a_arg) {
	return p::match(a_arg)(
	    pattern(as<int>(arg)) = [](auto i) { return QString::number(i); },
	    pattern(as<uint>(arg)) = [](auto u) { return QString::number(u); },
	    pattern(as<double>(arg)) = [](auto d) { return QString::number(d); },
	    pattern(_) = [] { return QString(""); });
}

QString DeviceModel::curveText(const TC::CurveSpec &spec) const {
	return QString{_("Curve: %1")}.arg(m_names.value(spec.inputPath, spec.inputPath));
}

QString DeviceModel::curveToolTip(const TC::CurveSpec &spec) const {
	auto kind = spec.interpolation == TC::Interpolation::Monotone ? _("smooth") : _("linear");
	return QString{_("%1 (%2)")}.arg(curveText(spec), kind);
}

QStandardItem *DeviceModel::createAssignable(
    const QJsonObject &node, AssignableItemData itemData, const QString &name) {
	auto path = node["path"].toString();

	AssignableProxy::State state;
	if (node["curve"].isObject())
		state.curve = TC::CurveSpec::fromJson(node["curve"].toObject());
	state.curveState = node["curveState"].toString();
	state.inProfile = node["inProfile"].toBool();
	state.hasReset = node["hasReset"].toBool();

	auto ifaceItem = new AssignableItem(itemData.unit(), this);
	auto proxy = new AssignableProxy(path, state, this);
	m_assignables.append(ifaceItem);

	// Whether the curve failed and the row should stay red
	auto failed = std::make_shared<bool>(state.curveState == "failed");
	auto failMessage = std::make_shared<QString>();

	auto updateToolTip = [=] {
		QString text;
		if (*failed)
			text = QString{_("Curve stopped: %1")}.arg(
			    failMessage->isEmpty() ? _("sensor or write error") : *failMessage);
		else if (proxy->curve().has_value())
			text = curveToolTip(*proxy->curve());
		else if (proxy->inProfile())
			text = QString{_("Profile: %1")}.arg(m_activeProfile);
		else
			text = _("Default");
		ifaceItem->setToolTip(text);
	};

	auto updateControl = [=] {
		ifaceItem->setControlText(proxy->curve().has_value()
					      ? std::optional(curveText(*proxy->curve()))
					      : std::nullopt);
	};

	QVariant pv;
	pv.setValue(proxy);
	ifaceItem->setData(pv, AssignableProxyRole);
	QVariant v;
	v.setValue(itemData);
	ifaceItem->setData(v, AssignableRole);
	m_assignableProxyHash.insert(ifaceItem, proxy);

	// Set initial text to current value (one-time at startup)
	std::optional<AssignmentArgument> current;
	if (node["value"].isDouble()) {
		auto d = node["value"].toDouble();
		p::match(itemData.assignableInfo())(
		    pattern(as<RangeInfo>(arg)) =
			[&](auto ri) {
				if (std::holds_alternative<Range<int>>(ri))
					current = static_cast<int>(d);
				else
					current = d;
			},
		    pattern(as<EnumerationVec>(_)) = [&] { current = static_cast<uint>(d); });
	}
	ifaceItem->setCurrentValueText(displayText(current, itemData));
	updateControl();
	updateToolTip();
	if (*failed)
		ifaceItem->setData(errorColor(), Qt::BackgroundRole);

	connect(proxy, &AssignableProxy::curveChanged, this, [=] {
		updateControl();
		updateToolTip();
	});

	connect(proxy, &AssignableProxy::curveStateChanged, this,
	    [=](QString state, QString message) {
		    *failed = state == "failed";
		    *failMessage = message;
		    ifaceItem->setData(*failed ? QVariant{errorColor()} : QVariant{}, Qt::BackgroundRole);
		    updateToolTip();
		    if (*failed)
			    emit errorOccurred(QString{_("%1: curve stopped: %2")}.arg(name, message));
	    });

	connect(proxy, &AssignableProxy::currentValueChanged, this,
	    [=](std::optional<AssignmentArgument> value) {
		    ifaceItem->setCurrentValueText(displayText(value, itemData));
	    });

	connect(ifaceItem, &AssignableItem::assignableDataChanged, [=](QVariant v) {
		// Only show checkbox when value has been changed
		ifaceItem->setCheckable(true);
		ifaceItem->setCheckState(Qt::Checked);
		proxy->setValue(v);
		ifaceItem->setData(unappliedColor(), Qt::BackgroundRole);
	});

	connect(ifaceItem, &AssignableItem::committalChanged, [=](bool on) {
		QVariant colorData = (on) ? unappliedColor() : QVariant();
		ifaceItem->setData(colorData, Qt::BackgroundRole);
	});

	auto clearPending = [=] {
		// Make unchecked item uncheckable too
		// TODO: do this as soon as item is unchecked, haven't found a good way so far
		ifaceItem->setCheckState(Qt::Unchecked);
		ifaceItem->setCheckable(false);
		// What the fuck do I need to this for?
		ifaceItem->setData(QVariant(), Qt::CheckStateRole);
	};

	connect(proxy, &AssignableProxy::applied, this,
	    [=](std::optional<AssignmentError> err, QVariant sent) {
		    bool success = !err.has_value();

		    if (success && sent.isValid())
			    ifaceItem->applyTargetText();
		    else
			    // Failed, or a reset which doesn't use the pending value
			    ifaceItem->clearTargetText();

		    if (!success)
			    emit errorOccurred(QString{_("%1: %2")}.arg(
				name, AssignableProxy::errorText(*err)));
		    updateToolTip();

		    // Fade out result color
		    auto startColor = !success ? errorColor() : successColor();
		    auto anim = new QVariantAnimation;
		    anim->setDuration(fadeOutTime());
		    anim->setStartValue(startColor);
		    anim->setEndValue(QPalette().color(QPalette::Base));

		    connect(anim, &QVariantAnimation::valueChanged, [=](QVariant v) {
			    QVariant iv;
			    iv.setValue(v.value<QColor>());
			    ifaceItem->setData(iv, Qt::BackgroundRole);
		    });

		    connect(anim, &QVariantAnimation::finished, [=] {
			    // Set invalid color to 'reset' the color
			    ifaceItem->setData(*failed ? QVariant{errorColor()} : QVariant{},
				Qt::BackgroundRole);
		    });

		    anim->start(QAbstractAnimation::DeleteWhenStopped);
	    });

	// A reset that was done with a pending value, or a value overwritten by a reset
	connect(proxy, &AssignableProxy::applied, this,
	    [=](std::optional<AssignmentError>, QVariant sent) {
		    if (!sent.isValid()) {
			    proxy->setValue(QVariant());
			    clearPending();
		    }
	    });

	connect(this, &DeviceModel::changesApplied, [=] {
		// Don't apply if unchecked
		if (ifaceItem->checkState() == Qt::Checked) {
			proxy->apply();
		} else {
			ifaceItem->clearTargetText();
		}
		clearPending();
	});

	connect(this, &DeviceModel::changesDiscarded, [=] {
		if (ifaceItem->checkState() != Qt::Checked)
			return;
		proxy->setValue(QVariant());
		ifaceItem->clearTargetText();
		auto data = ifaceItem->data(AssignableRole).value<AssignableItemData>();
		data.setValue(QVariant());
		ifaceItem->setData(QVariant::fromValue(data), AssignableRole);
		ifaceItem->setData(*failed ? QVariant{errorColor()} : QVariant{}, Qt::BackgroundRole);
		clearPending();
	});
	return ifaceItem;
}

QString DeviceModel::displayText(
    std::optional<AssignmentArgument> currentValue, AssignableItemData data) {
	auto defVal = _("No value set");
	if (!currentValue.has_value())
		return defVal;

	auto a_info = data.assignableInfo();
	// Try to get text representation of current enum
	if (std::holds_alternative<EnumerationVec>(a_info) &&
	    std::holds_alternative<uint>(currentValue.value())) {
		auto enumVec = std::get<EnumerationVec>(a_info);
		auto index = std::get<uint>(currentValue.value());
		// Find the key
		for (auto &e : enumVec) {
			if (index == e.key) {
				return QString::fromStdString(e.name);
			}
		}
		qWarning("Tried to get name for invalid Enumeration index %u", index);
		return defVal;
	}

	if (std::holds_alternative<RangeInfo>(a_info)) {
		return fromAssignmentArgument(currentValue.value());
	}
	return defVal;
}

QVariant DeviceModel::data(const QModelIndex &index, int role) const {
	if (index.column() != DeviceModel::NameColumn && role == DeviceModel::NodeNameRole) {
		// Get name from adjacent column
		auto nameIndex = this->index(index.row(), DeviceModel::NameColumn, index.parent());
		return nameIndex.data(Qt::DisplayRole);
	}
	if (index.column() != InterfaceColumn && role == DynamicReadableProxyRole) {
		auto idx = this->index(index.row(), DeviceModel::InterfaceColumn, index.parent());
		return idx.data(DynamicReadableProxyRole);
	}
	return QStandardItemModel::data(index, role);
}

std::optional<QStandardItem *> DeviceModel::setupAssignable(
    const QJsonObject &node, const QString &name) {
	auto unit = optString(node["unit"]);
	auto info = node["info"].toObject();
	auto type = info["type"].toString();

	if (type == "range") {
		RangeInfo range;
		if (info["integer"].toBool())
			range = Range<int>{info["min"].toInt(), info["max"].toInt()};
		else
			range = Range<double>{info["min"].toDouble(), info["max"].toDouble()};
		return createAssignable(node, AssignableItemData{range, unit}, name);
	} else if (type == "enum") {
		EnumerationVec enums;
		for (auto e : info["entries"].toArray()) {
			auto entry = e.toObject();
			enums.push_back(Enumeration{
			    entry["name"].toString().toStdString(), static_cast<uint>(entry["key"].toInt())});
		}
		return createAssignable(node, AssignableItemData{enums, unit}, name);
	}
	return std::nullopt;
}

template <typename T>
void updateReadItemText(QStandardItem *item, T value, std::optional<QString> unit) {
	// Form a string of the form "1000 MHz" if has unit
	QString valueText;
	if (std::is_same<T, double>())
		// Show two decimals
		valueText = QString{"%1"}.arg(static_cast<double>(value), 0, 'f', 2);
	else
		valueText = QString{"%1"}.arg(value);

	auto text = (unit.has_value()) ? QString("%1 %2").arg(valueText).arg(unit.value())
				       : QString("%1").arg(valueText);
	item->setText(text);
}

std::optional<QStandardItem *> DeviceModel::setupDynReadable(const QJsonObject &node) {
	auto item = new QStandardItem;
	auto unit = optString(node["unit"]);
	auto proxy = new DynamicReadableProxy(node["path"].toString(), unit, this);
	QVariant v;
	v.setValue(proxy);
	item->setData(v, DynamicReadableProxyRole);

	connect(proxy, &DynamicReadableProxy::valueChanged, [=](ReadResult res) {
		p::match(res)(
		    pattern(as<ReadableValue>(arg)) =
			[=](auto rv) {
				p::match(rv)(
				    pattern(as<double>(arg)) =
					[=](auto d) { updateReadItemText(item, d, unit); },
				    pattern(as<int>(arg)) =
					[=](auto i) { updateReadItemText(item, i, unit); },
				    pattern(as<uint>(arg)) =
					[=](auto u) { updateReadItemText(item, u, unit); },
				    pattern(_) = [] {});
			},
		    pattern(_) = [] {});
	});

	return item;
}

std::optional<QStandardItem *> DeviceModel::setupStaticReadable(const QJsonObject &node) {
	auto v = node["value"];
	QString value = v.isString() ? v.toString() : QString::number(v.toDouble());
	auto unit = optString(node["unit"]);
	if (unit.has_value())
		value += " " + *unit;

	auto item = new QStandardItem;
	item->setData(value, Qt::DisplayRole);
	return item;
}
