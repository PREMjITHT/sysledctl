# SPDX-License-Identifier: MIT

project(
  'sysledctl',
  'c',
  version: '0.1.0',
  license: 'MIT',
  meson_version: '>=0.56.0',
  default_options: [
    'c_std=c11',
    'warning_level=3',
  ],
)

public_inc = include_directories('include')
private_inc = include_directories('src')

install_headers('include/sysled/sysled.h', subdir: 'sysled')

lib_srcs = files(
  'src/sysfs.c',
  'src/sysled.c',
  'src/discovery/discover.c',
  'src/discovery/classify.c',
  'src/control/brightness.c',
  'src/control/multicolor.c',
  'src/control/pattern.c',
)

libsysled = library(
  'sysled',
  lib_srcs,
  include_directories: [public_inc, private_inc],
  gnu_symbol_visibility: 'hidden',
  version: meson.project_version(),
  soversion: '0',
  install: true,
)

libsysled_dep = declare_dependency(
  link_with: libsysled,
  include_directories: public_inc,
)

pkg = import('pkgconfig')
pkg.generate(
  libsysled,
  name: 'sysled',
  filebase: 'sysled',
  description: 'Generic Linux LED class control library',
)

if get_option('build_cli')
  executable(
    'sysledctl',
    'tools/sysledctl/sysledctl.c',
    dependencies: libsysled_dep,
    install: true,
  )
endif

if get_option('build_tests')
  test_names = [
    'test_discovery',
    'test_solo',
    'test_brightness',
    'test_multicolor',
    'test_pattern',
  ]

  foreach t : test_names
    exe = executable(
      t,
      'tests/' + t + '.c',
      objects: libsysled.extract_all_objects(recursive: false),
      include_directories: [public_inc, private_inc],
    )
    test(t, exe)
  endforeach
endif
