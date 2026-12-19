#pragma once

#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Device.hpp"
#include "Tree.hpp"

#define TUXCLOCKER_PLUGIN_EXPORT(PluginType)                                                       \
	extern "C" __attribute__((visibility("default"))) PluginType __plugin;                     \
	PluginType __plugin;

#define TUXCLOCKER_PLUGIN_SYMBOL_NAME "__plugin"

namespace TuxClocker {
namespace Plugin {

enum class InitializationError {
	UnknownError
};

using namespace TuxClocker::Device;

class Plugin {
public:
	static std::string pluginDirName() { return "plugins"; }
	// Full path is efined at compile time
	static std::string pluginPath();
};

class DevicePlugin {
public:
	// Communicate plugin initialization success in this way since constructors cannot
	// communicate it.
	virtual std::optional<InitializationError> initializationError() = 0;
	virtual TreeNode<DeviceNode> deviceRootNode() = 0;
	virtual ~DevicePlugin() {}

	// Helper for loading all DevicePlugin's
	static std::optional<std::vector<std::shared_ptr<DevicePlugin>>> loadPlugins();
};

}; // namespace Plugin
}; // namespace TuxClocker
