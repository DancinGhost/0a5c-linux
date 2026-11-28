# SPDX-License-Identifier: LGPL-2.1-or-later
project('0a5c-linux', 'c',
  version: '0.1.0',
  license: 'LGPL-2.1-or-later',
  default_options: [
    'c_std=c11',
    'warning_level=3',
    'werror=true',
  ]
)

core_inc = include_directories('src/core')
shell_inc = include_directories('src/shell')

bcm5880_core = static_library('bcm5880_core',
  'src/core/bcm5880_proto.c',
  'src/core/bcm5880_state.c',
  include_directories: core_inc,
)

executable('bcm5880-inspect',
  'tools/bcm5880_inspect.c',
  include_directories: core_inc,
  link_with: bcm5880_core,
)

if get_option('tod')
  tod_dep = dependency('libfprint-2-tod-1', required: true)
  shared_module('fprint-2-tod1-bcm5880',
    'src/shell/bcm5880_driver.c',
    'src/shell/bcm5880_tod_entry.c',
    c_args: ['-DHAVE_LIBFPRINT_TOD=1'],
    include_directories: [core_inc, shell_inc],
    link_with: bcm5880_core,
    dependencies: [tod_dep],
    install: true,
    install_dir: tod_dep.get_variable('tod_drivers_dir'),
  )
endif

if get_option('tests')
  bcm5880_shell_mock = static_library('bcm5880_shell_mock',
    'src/shell/bcm5880_driver.c',
    'src/shell/fpi_bcm5880_mock.c',
    c_args: ['-DBCM5880_STANDALONE_SHIM=1'],
    include_directories: [core_inc, shell_inc],
    link_with: bcm5880_core,
  )

  test('proto', executable('test_proto', 'tests/test_proto.c',
    include_directories: core_inc, link_with: bcm5880_core))
  test('state_machine', executable('test_state_machine', 'tests/test_state_machine.c',
    include_directories: core_inc, link_with: bcm5880_core))
  test('driver_shell', executable('test_driver_shell', 'tests/test_driver_shell.c',
    c_args: ['-DBCM5880_STANDALONE_SHIM=1'],
    include_directories: [core_inc, shell_inc], link_with: bcm5880_shell_mock))
endif
