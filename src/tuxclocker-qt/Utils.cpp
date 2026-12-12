#include <Utils.hpp>

#include <QStandardPaths>

namespace Utils {

void traverseModel(
    const ModelTraverseCallback &cb, QAbstractItemModel *model, const QModelIndex &parent) {
	// Run callback on the index itself
	(void) cb(model, parent.parent(), parent.row());

	for (int i = 0; i < model->rowCount(parent); i++) {
		auto nextOpt = cb(model, parent, i);
		if (!nextOpt.has_value())
			// Returning nothing is used as indication we should stop traversing
			return;

		// We get the next index we should traverse, and the funtion does
		// its thing with the model and index
		auto nextIndex = nextOpt.value();
		if (model->hasChildren(nextIndex)) {
			traverseModel(cb, model, nextIndex);
		}
	}
}

QString cacheFilePath() {
	auto cacheDir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
	return QString("%1/tuxclocker.conf").arg(cacheDir);
}

} // namespace Utils
