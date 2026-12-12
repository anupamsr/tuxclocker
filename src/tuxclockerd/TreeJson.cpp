#include "TreeJson.hpp"

#include <QJsonArray>
#include <type_traits>
#include <variant>

using namespace TuxClocker;
using namespace TuxClocker::Device;

QString TreeJson::pathFor(const QString &parentPath, const DeviceNode &node) {
	return parentPath + QString::fromStdString(node.hash).replace(" ", "");
}

static QJsonValue toJson(const ReadableValue &v) {
	return std::visit(
	    [](auto &&x) -> QJsonValue {
		    using T = std::decay_t<decltype(x)>;
		    if constexpr (std::is_same_v<T, std::string>)
			    return QString::fromStdString(x);
		    else if constexpr (std::is_same_v<T, uint>)
			    return static_cast<qint64>(x);
		    else
			    return x;
	    },
	    v);
}

static QJsonValue toJson(const AssignmentArgument &v) {
	return std::visit(
	    [](auto x) -> QJsonValue {
		    if constexpr (std::is_same_v<decltype(x), uint>)
			    return static_cast<qint64>(x);
		    else
			    return x;
	    },
	    v);
}

static QJsonObject assignableJson(const QString &path, Assignable a, ProfileManager &profiles) {
	QJsonObject o;
	if (a.unit().has_value())
		o["unit"] = QString::fromStdString(*a.unit());

	QJsonObject info;
	auto assignableInfo = a.assignableInfo();
	if (auto ranges = std::get_if<RangeInfo>(&assignableInfo)) {
		info["type"] = "range";
		std::visit(
		    [&](auto r) {
			    info["min"] = r.min;
			    info["max"] = r.max;
			    info["integer"] = std::is_same_v<decltype(r.min), int>;
		    },
		    *ranges);
	} else {
		info["type"] = "enum";
		QJsonArray entries;
		for (auto &e : std::get<EnumerationVec>(assignableInfo))
			entries.append(QJsonObject{
			    {"key", static_cast<qint64>(e.key)}, {"name", QString::fromStdString(e.name)}});
		info["entries"] = entries;
	}
	o["info"] = info;

	auto current = a.currentValue();
	if (current.has_value())
		o["value"] = toJson(*current);
	auto def = profiles.store().defaultFor(path);
	if (def.has_value())
		o["default"] = def->value;
	o["hasReset"] = a.hasReset();
	// Whether the active profile changes this node
	auto active = profiles.store().profile(profiles.store().activeProfile());
	o["inProfile"] = active.has_value() && active->count(path) > 0;

	auto spec = profiles.curves().curve(path);
	if (spec.has_value())
		o["curve"] = spec->toJson();
	o["curveState"] = profiles.curves().state(path);
	return o;
}

static QJsonObject nodeJson(
    TreeNode<DeviceNode> node, const QString &parentPath, ProfileManager &profiles) {
	auto dev = node.value();
	auto path = TreeJson::pathFor(parentPath, dev);
	QJsonObject o{{"name", QString::fromStdString(dev.name)},
	    {"hash", QString::fromStdString(dev.hash)}, {"path", path}, {"kind", ""}};

	if (dev.interface.has_value()) {
		auto &iface = *dev.interface;
		if (auto a = std::get_if<Assignable>(&iface)) {
			o["kind"] = "assignable";
			auto extra = assignableJson(path, *a, profiles);
			for (auto it = extra.begin(); it != extra.end(); ++it)
				o[it.key()] = it.value();
		} else if (auto d = std::get_if<DynamicReadable>(&iface)) {
			o["kind"] = "dynamic";
			if (d->unit().has_value())
				o["unit"] = QString::fromStdString(*d->unit());
		} else if (auto s = std::get_if<StaticReadable>(&iface)) {
			o["kind"] = "static";
			o["value"] = toJson(s->value());
			if (s->unit().has_value())
				o["unit"] = QString::fromStdString(*s->unit());
		}
	}

	QJsonArray children;
	for (auto &child : node.children())
		children.append(nodeJson(child, path + "/", profiles));
	o["children"] = children;
	return o;
}

QJsonObject TreeJson::deviceTree(TreeNode<DeviceNode> root, ProfileManager &profiles) {
	QJsonArray roots;
	for (auto &child : root.children())
		roots.append(nodeJson(child, "/", profiles));
	return {{"version", 1}, {"activeProfile", profiles.store().activeProfile()}, {"nodes", roots}};
}

QJsonObject TreeJson::readAll(ProfileManager &profiles) {
	QJsonObject o;
	auto readables = profiles.curves().readables();
	for (auto it = readables.begin(); it != readables.end(); ++it) {
		auto res = it.value().read();
		if (auto v = std::get_if<ReadableValue>(&res))
			o[it.key()] = toJson(*v);
		else
			o[it.key()] = QJsonValue::Null;
	}
	return o;
}
