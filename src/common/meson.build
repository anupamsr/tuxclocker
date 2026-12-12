# Code shared by the daemon, the GUI and the tests
qt6_core_dep = dependency('qt6', modules : ['Core'])

libcommon = static_library('tuxclockercommon',
	['Curve.cpp', 'CurveSpec.cpp'],
	override_options : ['cpp_std=c++17'],
	include_directories : incdir,
	dependencies : qt6_core_dep,
	pic : true)

common_inc = include_directories('.')
