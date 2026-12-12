#include <DBusTypes.hpp>
#include <libintl.h>
#include <memory>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QSocketNotifier>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMetaType>
#include <QDebug>
#include <patterns.hpp>
#include <Plugin.hpp>
#include <Tree.hpp>

#include "AdaptorFactory.hpp"
#include "Authorizer.hpp"
#include "CurveController.hpp"
#include "ProfileManager.hpp"
#include "ProfileStore.hpp"
#include "TreeJson.hpp"

using namespace TuxClocker;
using namespace TuxClocker::Device;
using namespace TuxClocker::Plugin;
using namespace mpark::patterns;

namespace TCDBus = TuxClocker::DBus;

// systemd stops the daemon with SIGTERM. Quitting through the event loop instead
// of dying lets us hand fans back to the hardware first
static int g_signalFds[2] = {-1, -1};

static void signalHandler(int) {
	char c = 1;
	ssize_t r = write(g_signalFds[0], &c, 1);
	(void) r;
}

static bool installSignalHandlers() {
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, g_signalFds) != 0)
		return false;
	struct sigaction sa {};
	sa.sa_handler = signalHandler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_RESTART;
	return sigaction(SIGTERM, &sa, nullptr) == 0 && sigaction(SIGINT, &sa, nullptr) == 0;
}

int main(int argc, char **argv) {
	QCoreApplication a(argc, argv);
	a.setApplicationVersion(TUXCLOCKER_VERSION_STRING);

	QCommandLineParser parser;
	parser.addVersionOption();
	parser.process(a);

	// TODO: should numbers here be localized or not?
	setlocale(LC_MESSAGES, "");
	bindtextdomain("tuxclocker", TUXCLOCKER_LOCALE_PATH);
	bind_textdomain_codeset("tuxclocker", "UTF-8");
	textdomain("tuxclocker");

	if (!installSignalHandlers())
		qWarning("Couldn't install signal handlers: fans won't be reset on shutdown");
	// Without the socket pair the fd would be stdin (/dev/null under systemd), which is
	// always readable and would quit the daemon right away
	std::unique_ptr<QSocketNotifier> signalNotifier;
	if (g_signalFds[1] >= 0) {
		signalNotifier = std::make_unique<QSocketNotifier>(g_signalFds[1], QSocketNotifier::Read);
		QObject::connect(signalNotifier.get(), &QSocketNotifier::activated, [&] {
			char c;
			ssize_t r = read(g_signalFds[1], &c, 1);
			(void) r;
			a.quit();
		});
	}

	auto connection = QDBusConnection::systemBus();
	// Plugins are unloaded when this goes out of scope. Everything that holds a function from a
	// plugin (curves, profiles, adaptors) has to be destroyed before that, so keep this first
	auto plugins = DevicePlugin::loadPlugins();
	// Declared before the adaptors that refer to it
	CurveController curves;
	ProfileStore store{TUXCLOCKER_CONFIG_DIR, TUXCLOCKER_STATE_DIR};
	ProfileManager profiles{store, curves};
	Authorizer authorizer;
	profiles.setAuthorizer(&authorizer);
	QVector<QDBusAbstractAdaptor *> adaptors;
	QObject root;
	TreeNode<TCDBus::DeviceNode> dbusRootNode;

	std::function<void(TreeNode<DeviceNode>, QString, QString, TreeNode<TCDBus::DeviceNode> *)>
	    traverse;
	traverse = [&traverse, &connection, &adaptors, &root, &profiles](TreeNode<DeviceNode> node,
		       QString parentPath, QString parentName, TreeNode<TCDBus::DeviceNode> *dbusNode) {
		auto obj = new QObject(&root); // Is destroyed when root goes out of scope
		auto objName = QString::fromStdString(node.value().hash).replace(" ", "");
		auto thisPath = parentPath + objName;
		auto thisName = parentName.isEmpty() ? QString::fromStdString(node.value().name)
						     : parentName + " / " +
							   QString::fromStdString(node.value().name);
		QString ifaceName;
		adaptors.append(new NodeAdaptor(obj, node.value()));
		if_let(pattern(some(arg)) = node.value().interface) = [&](auto iface) {
			if_let(pattern(some(arg)) =
				   AdaptorFactory::adaptor(
					   obj, iface, thisPath, thisName, profiles)) = [&](auto adaptor) {
				adaptors.append(adaptor);
				// TODO: don't hardcode interface name
				// Maybe create an intermediate class that contains the interface
				// name to avoid this For some reason this throws a bad_cast when
				// using 'as' with pointer type
				match (*adaptor)(
				    pattern(as<AssignableAdaptor>(_)) =
					[&] { ifaceName = "org.tuxclocker.Assignable"; },
				    pattern(as<DynamicReadableAdaptor>(_)) =
					[&] { ifaceName = "org.tuxclocker.DynamicReadable"; },
				    pattern(as<StaticReadableAdaptor>(_)) =
					[&] { ifaceName = "org.tuxclocker.StaticReadable"; },
				    pattern(_) = [] {});
			};
		};
		if (!connection.registerObject(thisPath, obj))
			qDebug() << "Couldn't register object at path" << thisPath
				 << connection.lastError();

		auto thisDBusNode = TreeNode<TCDBus::DeviceNode>{{ifaceName, thisPath}};
		dbusNode->appendChild(thisDBusNode);
		qDebug() << thisPath;
		for (const auto &child : node.children())
			traverse(child, thisPath + "/", thisName, &dbusNode->childrenPtr()->back());
	};

	TreeNode<DeviceNode> lvl1nodes;
	if (plugins.has_value()) {
		for (auto &plugin : plugins.value()) {
			//  Root node should always be empty
			for (const auto &node : plugin->deviceRootNode().children()) {
				lvl1nodes.appendChild(node);
				traverse(node, "/", QString{}, &dbusRootNode);

				TreeNode<DeviceNode>::preorder(node,
				    [](auto val) { qDebug() << QString::fromStdString(val.name); });
			}
		}
	}
	auto ma = new MainAdaptor(
	    &root, [&] { return TreeJson::deviceTree(lvl1nodes, profiles); },
	    [&] { return TreeJson::readAll(profiles); });
	Q_UNUSED(ma);
	new ProfilesAdaptor(&root, profiles);
	connection.registerObject("/", &root);

	if (!connection.registerService("org.tuxclocker")) {
		qDebug() << "unable to register:" << connection.lastError().message();
		qDebug() << "errcode" << connection.lastError().type();
	}

	profiles.applyAtStartup();

	auto ret = a.exec();
	// Give fans controlled by curves back to the hardware
	curves.stopAll();
	return ret;
}
