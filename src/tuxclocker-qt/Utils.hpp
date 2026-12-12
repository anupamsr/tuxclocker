#pragma once

#include <DeviceModel.hpp>
#include <functional>
#include <optional>

namespace Utils {

using ModelTraverseCallback =
    std::function<std::optional<QModelIndex>(QAbstractItemModel *, const QModelIndex &, int)>;
using NodePath = QString;

// File path to save non-setting persistent data, eg. window geometry
QString cacheFilePath();

void traverseModel(
    const ModelTraverseCallback &, QAbstractItemModel *, const QModelIndex &parent = QModelIndex());

} // namespace Utils
