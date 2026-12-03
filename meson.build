project(
  'plainroot-cli',
  'c',
  version: '0.1.0',
  license: 'GPL-3.0-or-later',
  license_files: ['LICENSE'],
  meson_version: '>= 1.3.0',
  default_options: [
    'warning_level=3',
    'c_std=c11',
  ],
)

settings_client_dep = dependency('plainroot-settings-client', version: '>= 0.1.0')
audio_dep = dependency('plainroot-audio', version: '>= 0.1.0')
notifications_dep = dependency('plainroot-notifications', version: '>= 0.7.0')
plugins_client_dep = dependency('plainroot-plugins-client', version: '>= 0.1.1')
storage_client_dep = dependency('plainroot-storage-client', version: '>= 0.1.0')
storage_network_client_dep = dependency('plainroot-storage-network-client',
                                        version: '>= 0.1.0')
i18n_dep = dependency('plainroot-i18n', version: '>= 0.1.0')
glib_dep = dependency('glib-2.0', version: '>= 2.66')
appearance_cli = get_option('appearance_cli')
appearance_operations_dep = dependency('plainroot-appearance-operations',
                                       version: '>= 0.1.0',
                                       required: appearance_cli)
image_dep = dependency('plainroot-image', version: '>= 0.1.0',
                       required: appearance_cli)
appearance_cli_enabled = appearance_operations_dep.found() and image_dep.found()

auth_cli = get_option('auth_cli')
auth_dep = dependency('plainroot-auth', version: '>= 0.5.0', required: auth_cli)
auth_json_dep = dependency('jansson', required: auth_cli)
auth_cli_enabled = auth_dep.found() and auth_json_dep.found()

subdir('po')

cli_sources = [
  'src/main.c',
  'src/json_output.c',
  'src/commands.c',
  'src/output.c',
  'src/settings.c',
  'src/wallpaper.c',
  'src/visualizer.c',
  'src/widgets.c',
  'src/storage.c',
  'src/network.c',
  'src/notifications.c',
]
cli_dependencies = [settings_client_dep, audio_dep, plugins_client_dep, storage_client_dep,
                     storage_network_client_dep, notifications_dep, i18n_dep, glib_dep]
cli_c_args = ['-DPLAINROOT_CLI_VERSION="' + meson.project_version() + '"']
if appearance_cli_enabled
  cli_sources += [
    'src/appearance.c',
    'src/appearance_output.c',
    'src/appearance_wallpapers.c',
  ]
  cli_dependencies += [appearance_operations_dep, image_dep]
  cli_c_args += ['-DPLAINROOT_CLI_APPEARANCE_ENABLED=1']
endif

if auth_cli_enabled
  cli_sources += ['src/auth.c']
  cli_dependencies += [auth_dep, auth_json_dep]
  cli_c_args += ['-DPLAINROOT_CLI_AUTH_ENABLED=1']
endif

plainroot_ctl = executable(
  'plainroot-ctl',
  cli_sources,
  include_directories: include_directories('src'),
  dependencies: cli_dependencies,
  c_args: cli_c_args,
  install: true,
)

systemd_dep = dependency('libsystemd', method: 'pkg-config')
storage_cli_tests = executable(
  'plainroot-cli-storage-tests',
  'tests/storage_cli_test.c',
  dependencies: [systemd_dep, storage_client_dep],
  build_by_default: get_option('build_tests'),
)
test(
  'Storage CLI dispatches mount and unmount requests',
  find_program('bash'),
  args: [files('tests/run_storage_cli_test.sh'),
         storage_cli_tests, plainroot_ctl],
  timeout: 15,
)

network_cli_tests = executable(
  'plainroot-cli-network-tests',
  'tests/network_cli_test.c',
  dependencies: [systemd_dep, storage_network_client_dep],
  build_by_default: get_option('build_tests'),
)
test(
  'Network CLI lists, connects, and disconnects through typed Networkd client',
  find_program('bash'),
  args: [files('tests/run_network_cli_test.sh'),
         network_cli_tests, plainroot_ctl],
  timeout: 15,
)

if auth_cli_enabled
  auth_fixture = shared_module('plainroot-cli-auth-fixture', 'tests/auth_fixture.c',
    dependencies: [auth_dep],
    build_by_default: get_option('build_tests'),
  )
  test('Auth CLI lists repositories through the typed provider operation',
    find_program('bash'),
    args: [files('tests/run_auth_cli_test.sh'), auth_fixture, plainroot_ctl],
    timeout: 10,
  )
endif
