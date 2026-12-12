#pragma once

// The whole device tree as one JSON document, so a client can build its model from a
// single call instead of several D-Bus calls per node.
//
// Node: {name, hash, path, kind: "assignable"|"dynamic"|"static"|"", children: [...]}
//   dynamic:    unit?
//   static:     unit?, value
//   assignable: unit?, info: {type:"range", min, max, integer} | {type:"enum", entries:[{key,name}]},
//               value?, default?, hasReset, inProfile, curve?, curveState
// readAll: {path: value | null} for every dynamic readable

#include "ProfileManager.hpp"

#include <QJsonObject>
#include <Tree.hpp>

class TreeJson {
public:
	static QJsonObject deviceTree(
	    TuxClocker::TreeNode<TuxClocker::Device::DeviceNode> root, ProfileManager &profiles);
	static QJsonObject readAll(ProfileManager &profiles);
	// Matches the paths the daemon registers objects at
	static QString pathFor(const QString &parentPath, const TuxClocker::Device::DeviceNode &);
};
