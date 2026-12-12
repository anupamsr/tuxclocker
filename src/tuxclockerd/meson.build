qt6 = import('qt6')
qt6_dep = dependency('qt6',
	modules : ['DBus'])
	
boost_dep = dependency('boost', modules : ['system'])
	
patterns_inc = include_directories('../include/deps/patterns/include/mpark')
	
# Admin-editable profiles, and state the daemon maintains itself
config_dir_def = '-DTUXCLOCKER_CONFIG_DIR="/etc/tuxclocker"'
state_dir_def = '-DTUXCLOCKER_STATE_DIR="/var/lib/tuxclocker"'

moc_files = qt6.preprocess(moc_headers : ['Adaptors.hpp', 'CurveController.hpp', 'ProfileManager.hpp', 'Authorizer.hpp'],
	dependencies : qt6_dep)

sources = ['main.cpp', 'CurveController.cpp', 'ProfileStore.cpp', 'ProfileManager.cpp', 'Authorizer.cpp', 'TreeJson.cpp']
	
executable('tuxclockerd',
	sources,
	moc_files,
	override_options : ['cpp_std=c++17'],
	include_directories : [incdir, patterns_inc, common_inc],
	dependencies : [qt6_dep, boost_dep],
	link_with : [libtuxclocker, libcommon],
        cpp_args : [locale_path_def, version_string_def, config_dir_def, state_dir_def],
	install : true)
	
# DBus data directories
dbus_data_dir = join_paths(get_option('prefix'), get_option('datadir'), 'dbus-1')
dbus_system_services_dir = join_paths(dbus_data_dir, 'system.d')
install_data('org.tuxclocker.conf', install_dir : dbus_system_services_dir)

dbus_service_dir = join_paths(dbus_data_dir, 'system-services')

# Replace the binary path in dbus files
dbus_conf_data = configuration_data()
dbus_conf_data.set('tuxclocker_daemon_path',
	join_paths(join_paths(get_option('prefix'), get_option('bindir')),
		'tuxclockerd'))
		
configure_file(input : 'org.tuxclocker.service.in',
	output : 'org.tuxclocker.service',
	configuration : dbus_conf_data,
	install_dir : dbus_service_dir)



# systemd unit referenced by SystemdService= in org.tuxclocker.service
systemd_dep = dependency('systemd', required : false)
if systemd_dep.found()
	systemd_unit_dir = systemd_dep.get_variable(pkgconfig : 'systemdsystemunitdir',
		pkgconfig_define : ['prefix', get_option('prefix')])
else
	systemd_unit_dir = join_paths(get_option('prefix'), 'lib', 'systemd', 'system')
endif

configure_file(input : 'tuxclockerd.service.in',
	output : 'tuxclockerd.service',
	configuration : dbus_conf_data,
	install_dir : systemd_unit_dir)

# polkit action that gates changing hardware settings
install_data('org.tuxclocker.policy',
	install_dir : join_paths(get_option('prefix'), get_option('datadir'), 'polkit-1', 'actions'))

# administrators (sudo/wheel) may change settings without a prompt
install_data('50-org.tuxclocker.rules',
	install_dir : join_paths(get_option('prefix'), get_option('datadir'), 'polkit-1', 'rules.d'))
