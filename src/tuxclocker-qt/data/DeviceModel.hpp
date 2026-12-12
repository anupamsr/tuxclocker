#pragma once

#include "AssignableItem.hpp"
#include "AssignableItemData.hpp"
#include "DynamicReadableProxy.hpp"
#include <CurveSpec.hpp>

#include <Device.hpp>
#include <patterns.hpp>
#include <QFlags>
#include <QHash>
#include <QIcon>
#include <QJsonArray>
#include <QJsonObject>
#include <QStandardItemModel>
#include <QPalette>

namespace TC = TuxClocker;

// Why the fuck do I have to forward declare this?
class AssignableItem;
class AssignableProxy;

class DeviceModel : public QStandardItemModel {
public:
	// nodes is the "nodes" array of the daemon's deviceTree()
	DeviceModel(const QJsonArray &nodes, const QString &activeProfile, QObject *parent = nullptr);
	enum ColumnType {
		NameColumn = 0,	    // Node name
		InterfaceColumn = 1 // Column for presenting interfaces
	};

	enum Role {
		AssignableRole = Qt::UserRole, // Holds the data about the assignable
		AssignableProxyRole,
		DynamicReadableProxyRole,
		InterfaceTypeRole, // InterfaceType
		NodeNameRole,
		NodePathRole // DBus path
	};

	enum InterfaceFlag {
		Assignable = 1,
		DynamicReadable = 2,
		StaticReadable = 4,
		AllInterfaces = (Assignable | DynamicReadable | StaticReadable)
	};
	typedef QFlags<InterfaceFlag> InterfaceFlags;

	// For decoupling AssignableItems created in the model
	void applyChanges() { emit changesApplied(); }
	void discardChanges() { emit changesDiscarded(); }
	// Assignables with a value that hasn't been sent yet
	int pendingCount() const;
	QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
	static QIcon assignableIcon() { return QIcon::fromTheme("edit-entry"); }
	// Get AssignableProxy of an item
	std::optional<const AssignableProxy *> assignableProxyFromItem(QStandardItem *item);
	// AssignableProxies are associated with both row items
	// QVariant data(QModelIndex&);
	static QIcon dynamicReadableIcon() { return QIcon(":/ruler.svg"); }
	static QIcon staticReadableIcon() { return QIcon::fromTheme("help-about"); }
signals:
	void changesApplied();
	void changesDiscarded();
	// Something the user should see, eg. a failed assignment
	void errorOccurred(QString text);
private:
	Q_OBJECT

	QHash<QStandardItem *, AssignableProxy *> m_assignableProxyHash;
	QVector<AssignableItem *> m_assignables;
	// Display names of nodes by path, for describing what a curve reads
	QHash<QString, QString> m_names;
	QString m_activeProfile;

	void collectNames(const QJsonArray &nodes, const QString &prefix);
	void addNodes(const QJsonArray &nodes, QStandardItem *parent);

	// Separate handling interfaces since otherwise we run out of columns
	QStandardItem *createAssignable(
	    const QJsonObject &node, AssignableItemData data, const QString &name);
	std::optional<QStandardItem *> setupAssignable(const QJsonObject &node, const QString &name);
	std::optional<QStandardItem *> setupDynReadable(const QJsonObject &node);
	std::optional<QStandardItem *> setupStaticReadable(const QJsonObject &node);
	QString curveText(const TC::CurveSpec &) const;
	QString curveToolTip(const TC::CurveSpec &) const;
	QString displayText(std::optional<TC::Device::AssignmentArgument>, AssignableItemData data);
	constexpr int fadeOutTime() { return 5000; } // milliseconds
	constexpr int transparency() { return 120; } // 0-255
	// Colors for items
	QColor connectionColor() { return QColor(0, 0, 255, transparency()); }	// blue
	QColor errorColor() { return QColor(255, 0, 0, transparency()); }	// red
	QColor unappliedColor() { return QColor(255, 255, 0, transparency()); } // yellow
	QColor successColor() { return QColor(0, 255, 0, transparency()); }	// green
};
