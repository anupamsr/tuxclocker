incdir_tests = [ incdir, '../plugins/' ]

# https://github.com/mesonbuild/meson/issues/2518
# TODO: remove the if when this issue is fixed
if get_option('test') and libdrm_dep.found() and libdrm_amdgpu.found()
	amdtests = executable('amdtest',
		'Tests.cpp', '../plugins/AMDUtils.cpp', '../plugins/Utils.cpp',
		# Find sample AMD files
		cpp_args : '-DPROJECT_ROOT="@0@"'.format(meson.project_source_root()),
		include_directories : [ incdir_tests, fplus_inc ],
		dependencies : [ libdrm_amdgpu, libdrm_dep, boost_dep ])

	test('AMD parsing', amdtests,
		protocol : 'exitcode')
endif

if get_option('test')
	curvetests = executable('curvetest',
		'CurveTests.cpp',
		override_options : ['cpp_std=c++17'],
		include_directories : [ incdir, common_inc ],
		dependencies : qt6_core_dep,
		link_with : libcommon)

	test('Curve', curvetests, protocol : 'exitcode')
endif

if get_option('test')
	qt6_test = import('qt6')
	controller_moc = qt6_test.preprocess(
		moc_headers : ['../tuxclockerd/CurveController.hpp', '../tuxclockerd/ProfileManager.hpp', '../tuxclockerd/Authorizer.hpp'],
		dependencies : qt6_core_dep)

	controllertests = executable('curvecontrollertest',
		'CurveControllerTests.cpp', '../tuxclockerd/CurveController.cpp',
		'../tuxclockerd/ProfileStore.cpp', '../tuxclockerd/ProfileManager.cpp',
		'../tuxclockerd/Authorizer.cpp', controller_moc,
		override_options : ['cpp_std=c++17'],
		include_directories : [ incdir, common_inc, '../tuxclockerd' ],
		dependencies : [qt6_core_dep, dependency('qt6', modules : ['DBus'])],
		link_with : libcommon)

	test('Curve controller', controllertests, protocol : 'exitcode')
endif

if get_option('test')
	profiletests = executable('profiletest',
		'ProfileTests.cpp', '../tuxclockerd/CurveController.cpp',
		'../tuxclockerd/ProfileStore.cpp', '../tuxclockerd/ProfileManager.cpp', '../tuxclockerd/Authorizer.cpp', controller_moc,
		override_options : ['cpp_std=c++17'],
		include_directories : [ incdir, common_inc, '../tuxclockerd' ],
		dependencies : [qt6_core_dep, dependency('qt6', modules : ['DBus'])],
		link_with : libcommon)

	test('Profiles', profiletests, protocol : 'exitcode')
endif
