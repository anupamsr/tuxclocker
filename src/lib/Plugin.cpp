#include <Plugin.hpp>

#include <cstdlib>
#include <dlfcn.h>
#include <filesystem>

using namespace TuxClocker::Plugin;

namespace fs = std::filesystem;

std::string Plugin::pluginPath() { return TC_PLUGIN_PATH; }

std::optional<std::vector<std::shared_ptr<DevicePlugin>>> DevicePlugin::loadPlugins() {
	std::vector<std::shared_ptr<DevicePlugin>> retval;

	std::string pluginPath;
	const char *pluginPathEnv = std::getenv("TUXCLOCKER_PLUGIN_PATH");

	// Use plugin path from environment if it exists
	if (pluginPathEnv)
		pluginPath = pluginPathEnv;
	else
		pluginPath = Plugin::pluginPath();

	for (const fs::directory_entry &entry : fs::directory_iterator(pluginPath)) {
		// Not everything in the directory has to be a loadable plugin, so skip failures
		std::shared_ptr<void> library{
		    dlopen(entry.path().c_str(), RTLD_LAZY | RTLD_LOCAL), [](void *handle) {
			    if (handle)
				    dlclose(handle);
		    }};
		if (!library)
			continue;

		auto symbol = dlsym(library.get(), TUXCLOCKER_PLUGIN_SYMBOL_NAME);
		if (!symbol)
			continue;

		// Aliasing constructor: keeps the library loaded as long as the plugin is referenced
		retval.emplace_back(library, static_cast<DevicePlugin *>(symbol));
		std::cout << "found plugin at " << entry.path().string() << "\n";
	}

	if (retval.empty())
		return std::nullopt;
	return retval;
}
