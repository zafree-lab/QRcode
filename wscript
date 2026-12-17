#! /usr/bin/env python
# encoding: utf-8

APPNAME = 'qrcode'
VERSION = '2.0.0'

top = '.'
out = 'build'


def options(opt):
	opt.load('compiler_cxx')
	grp = opt.add_option_group('QRcode options')
	grp.add_option('--shared', action='store_true', default=False,
		help='Build qrcode as a shared library (DLL/.so)')
	grp.add_option('--no-tests', action='store_true', default=False,
		help='Disable building the C++17 unit test executable')
	grp.add_option('--debug', action='store_true', default=False,
		help='Build with debug symbols and without optimizations')


def configure(conf):
	conf.load('compiler_cxx')
	conf.env.QRCODE_SHARED = conf.options.shared
	conf.env.QRCODE_TESTS = not conf.options.no_tests
	conf.env.QRCODE_DEBUG = conf.options.debug

	if conf.env.CXX_NAME == 'msvc':
		conf.env.append_unique('CXXFLAGS', ['/std:c++17', '/EHsc', '/W4'])
		if conf.env.QRCODE_DEBUG:
			conf.env.append_unique('CXXFLAGS', ['/Od', '/Zi', '/MDd'])
			conf.env.append_unique('LINKFLAGS', ['/DEBUG'])
		else:
			conf.env.append_unique('CXXFLAGS', ['/O2', '/DNDEBUG', '/MD'])
	else:
		conf.env.append_unique('CXXFLAGS', ['-std=c++17', '-Wall', '-Wextra'])
		if conf.env.QRCODE_DEBUG:
			conf.env.append_unique('CXXFLAGS', ['-O0', '-g'])
		else:
			conf.env.append_unique('CXXFLAGS', ['-O2', '-DNDEBUG'])


def build(bld):
	lib_features = 'cxx cxxshlib' if bld.env.QRCODE_SHARED else 'cxx cxxstlib'
	defines = ['QRCODE_SHARED', 'QRCODE_BUILD_DLL'] if bld.env.QRCODE_SHARED else []
	export_defines = ['QRCODE_SHARED'] if bld.env.QRCODE_SHARED else []

	bld(
		features=lib_features,
		source='QRCode.cpp',
		target='qrcode',
		includes='.',
		defines=defines,
		export_includes='.',
		export_defines=export_defines,
	)

	if bld.env.QRCODE_TESTS:
		bld.program(
			source='test/test_qrcode.cpp',
			target='test_qrcode',
			use='qrcode',
		)
