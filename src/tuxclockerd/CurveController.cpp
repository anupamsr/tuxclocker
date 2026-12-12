#include "CurveController.hpp"

#include <algorithm>
#include <cmath>
#include <QDebug>
#include <variant>

using namespace TuxClocker;
using namespace TuxClocker::Device;

static std::optional<double> toDouble(const ReadResult &result) {
	auto value = std::get_if<ReadableValue>(&result);
	if (!value)
		return std::nullopt;
	if (auto i = std::get_if<int>(value))
		return *i;
	if (auto u = std::get_if<uint>(value))
		return *u;
	// NaN/inf can't be placed on the curve, count them as read errors
	if (auto d = std::get_if<double>(value); d && std::isfinite(*d))
		return *d;
	return std::nullopt;
}

CurveController::CurveController(QObject *parent) : QObject(parent) {
	m_timer.setInterval(m_interval);
	connect(&m_timer, &QTimer::timeout, this, &CurveController::tick);
}

void CurveController::registerReadable(const QString &path, DynamicReadable readable) {
	m_readables.insert(path, readable);
}

void CurveController::registerAssignable(const QString &path, Assignable assignable) {
	m_assignables.insert_or_assign(path, assignable);
}

std::optional<AssignmentError> CurveController::setCurve(
    const QString &path, const CurveSpec &spec) {
	auto assignable = m_assignables.find(path);
	if (assignable == m_assignables.end())
		return AssignmentError::InvalidArgument;
	if (!std::holds_alternative<RangeInfo>(assignable->second.assignableInfo()))
		return AssignmentError::InvalidArgument;
	if (!m_readables.contains(spec.inputPath))
		return AssignmentError::InvalidArgument;
	auto curve = spec.curve();
	if (!curve.has_value())
		return AssignmentError::InvalidArgument;

	// Replacing a curve doesn't reset the hardware in between
	m_entries.insert_or_assign(path, Entry{spec, *curve});
	updateTimer();
	emit stateChanged(path, "running", QString{});
	tickEntry(path, m_entries.at(path));
	return std::nullopt;
}

void CurveController::clearCurve(const QString &path) { removeEntry(path, true); }

void CurveController::release(const QString &path) { removeEntry(path, false); }

void CurveController::removeEntry(const QString &path, bool reset) {
	auto it = m_entries.find(path);
	if (it == m_entries.end())
		return;
	m_entries.erase(it);
	updateTimer();

	if (reset) {
		auto assignable = m_assignables.find(path);
		if (assignable != m_assignables.end() && assignable->second.hasReset()) {
			auto err = assignable->second.reset();
			if (err.has_value())
				qWarning() << "Couldn't reset" << path << "after stopping its curve";
		}
	}
	emit stateChanged(path, "stopped", QString{});
}

void CurveController::stopAll() {
	// removeEntry modifies the map
	QList<QString> paths;
	for (auto &[path, entry] : m_entries)
		paths.append(path);
	for (auto &path : paths)
		removeEntry(path, true);
}

std::optional<CurveSpec> CurveController::curve(const QString &path) const {
	auto it = m_entries.find(path);
	if (it == m_entries.end())
		return std::nullopt;
	return it->second.spec;
}

QString CurveController::state(const QString &path) const {
	auto it = m_entries.find(path);
	if (it == m_entries.end())
		return "stopped";
	return it->second.state == State::Running ? "running" : "failed";
}

void CurveController::updateTimer() {
	bool anyRunning = std::any_of(m_entries.begin(), m_entries.end(),
	    [](auto &e) { return e.second.state == State::Running; });
	if (anyRunning && !m_timer.isActive())
		m_timer.start();
	else if (!anyRunning)
		m_timer.stop();
}

void CurveController::tick() {
	for (auto &[path, entry] : m_entries)
		if (entry.state == State::Running)
			tickEntry(path, entry);
}

void CurveController::fail(const QString &path, Entry &entry, const QString &message) {
	qWarning() << "Curve for" << path << "failed:" << message;
	entry.state = State::Failed;

	// Hand control back to the hardware, or the safest thing we can do without that
	auto &assignable = m_assignables.at(path);
	if (assignable.hasReset()) {
		if (assignable.reset().has_value())
			qWarning() << "Couldn't reset" << path;
	} else {
		auto &points = entry.curve.points();
		auto maxY = std::max_element(points.begin(), points.end(),
		    [](auto &l, auto &r) { return l.y < r.y; })->y;
		if (std::holds_alternative<RangeInfo>(assignable.assignableInfo())) {
			auto info = std::get<RangeInfo>(assignable.assignableInfo());
			// Hand-edited curves can go past the range, which the hardware would refuse
			if (auto r = std::get_if<Range<int>>(&info))
				assignable.assign(
				    std::clamp(static_cast<int>(std::lround(maxY)), r->min, r->max));
			else {
				auto &dr = std::get<Range<double>>(info);
				assignable.assign(std::clamp(maxY, dr.min, dr.max));
			}
		}
	}
	updateTimer();
	emit stateChanged(path, "failed", message);
}

void CurveController::tickEntry(const QString &path, Entry &entry) {
	auto readable = m_readables.find(entry.spec.inputPath);
	if (readable == m_readables.end()) {
		fail(path, entry, "Input is gone");
		return;
	}

	// Don't give up on single read errors, they happen under load
	auto reading = toDouble(readable->read());
	if (!reading.has_value()) {
		if (++entry.failures >= m_maxFailures)
			fail(path, entry, "Couldn't read the input");
		return;
	}

	double target = entry.curve.evaluate(*reading);

	// Raise immediately, lower only after the input has dropped far enough below the
	// reading that raised it. Avoids flapping around a point. Only a falling input is
	// held back: on a decreasing curve a rising input lowers the output right away
	if (entry.lastTarget.has_value() && target < *entry.lastTarget) {
		if (*reading < entry.referenceInput &&
		    *reading > entry.referenceInput - entry.spec.hysteresis)
			return;
	}
	if (!entry.lastTarget.has_value() || target != *entry.lastTarget)
		entry.referenceInput = *reading;
	entry.lastTarget = target;

	auto &assignable = m_assignables.at(path);
	auto info = std::get<RangeInfo>(assignable.assignableInfo());
	AssignmentArgument arg;
	double assigned;
	if (auto r = std::get_if<Range<int>>(&info)) {
		int v = std::clamp(static_cast<int>(std::lround(target)), r->min, r->max);
		arg = v;
		assigned = v;
	} else {
		auto &dr = std::get<Range<double>>(info);
		assigned = std::clamp(target, dr.min, dr.max);
		arg = assigned;
	}

	// Don't write to the hardware if nothing changed
	if (entry.lastAssigned.has_value() && *entry.lastAssigned == assigned) {
		entry.failures = 0;
		return;
	}

	auto err = assignable.assign(arg);
	if (err.has_value()) {
		if (++entry.failures >= m_maxFailures)
			fail(path, entry, "Couldn't set the value");
		return;
	}
	entry.failures = 0;
	entry.lastAssigned = assigned;
}
