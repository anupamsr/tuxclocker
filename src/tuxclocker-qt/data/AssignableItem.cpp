#include "AssignableItem.hpp"

#include <algorithm>
#include <CurveSpec.hpp>
#include <libintl.h>

#define _(String) gettext(String)

using namespace TuxClocker::Device;

Q_DECLARE_METATYPE(AssignableItemData)

void AssignableItem::setData(const QVariant &v, int role) {
	if (role == DeviceModel::AssignableRole) {
		auto data = v.value<AssignableItemData>().value();
		// Value is not empty
		if (data.isValid()) {
			updateText(v.value<AssignableItemData>());

			QVariant vr;
			vr.setValue(data);
			emit assignableDataChanged(vr);
		}
	}
	if (role == Qt::CheckStateRole) {
		bool state = v.toBool();
		m_committed = state;
		emit committalChanged(state);
	}
	QStandardItem::setData(v, role);
}

QString AssignableItem::appendUnit(QString text) {
	if (m_unit.has_value())
		return QString{"%1 %2"}.arg(text, m_unit.value());
	return text;
}

QString AssignableItem::currentText() {
	return m_controlText.has_value() ? *m_controlText : appendUnit(m_currentValueText);
}

void AssignableItem::setControlText(std::optional<QString> text) {
	m_controlText = text;
	// Redraw with whatever is pending
	setCurrentValueText(m_currentValueText);
}

void AssignableItem::setCurrentValueText(QString text) {
	m_currentValueText = text;

	QString targetText;
	// Don't show unit when target is parametrization
	if (m_currentTargetData.parametrizationText.has_value()) {
		targetText = m_currentTargetData.parametrizationText.value();
	} else if (m_currentTargetData.valueText.has_value()) {
		targetText = appendUnit(m_currentTargetData.valueText.value());
	} else {
		setText(currentText());
		return;
	}
	setText(QString{"%1 -> %2"}.arg(currentText(), targetText));
}

void AssignableItem::applyTargetText() {
	if (m_currentTargetData.valueText.has_value()) {
		m_currentValueText = m_currentTargetData.valueText.value();
		// A plain value replaces whatever controlled it
		m_controlText = std::nullopt;
	}

	m_currentTargetData.valueText = std::nullopt;
	m_currentTargetData.parametrizationText = std::nullopt;
	setText(currentText());
}

void AssignableItem::clearTargetText() {
	m_currentTargetData.valueText = std::nullopt;
	m_currentTargetData.parametrizationText = std::nullopt;
	setText(currentText());
}

void AssignableItem::updateText(QString &text) { setText(appendUnit(text)); }

void AssignableItem::updateText(AssignableItemData data) {
	QString targetText;
	if (data.value().canConvert<TuxClocker::CurveSpec>()) {
		auto target = _("(Curve)");
		m_currentTargetData.parametrizationText = target;
		targetText = target;
		goto ret;
	}

	if (std::holds_alternative<RangeInfo>(data.assignableInfo())) {
		targetText = appendUnit(data.value().toString());
		m_currentTargetData.valueText = data.value().toString();
		goto ret;
	}

	if (std::holds_alternative<EnumerationVec>(data.assignableInfo())) {
		auto key = data.value().toUInt();
		auto enumVec = std::get<EnumerationVec>(data.assignableInfo());

		// Enumeration keys are not necessarily indices
		auto it = std::find_if(enumVec.begin(), enumVec.end(),
		    [key](const auto &e) { return e.key == key; });
		if (it != enumVec.end()) {
			targetText = QString::fromStdString(it->name);
			m_currentTargetData.valueText = targetText;
		} else {
			// This could arise from the settings being edited manually
			qWarning("Trying to set Enumeration with invalid key %u!", key);
			m_currentTargetData.valueText = QString::number(key);
			targetText = QString::number(key);
		}
	}
ret:
	setText(QString{"%1 -> %2"}.arg(currentText(), targetText));
}
