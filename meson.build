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
i18n_dep = dependency('plainroot-i18n', version: '>= 0.1.0')
glib_dep = dependency('glib-2.0', version: '>= 2.66')

subdir('po')

executable(
  'plainroot-ctl',
  [
    'src/main.c',
    'src/commands.c',
    'src/output.c',
    'src/settings.c',
    'src/wallpaper.c',
  ],
  include_directories: include_directories('src'),
  dependencies: [settings_client_dep, i18n_dep, glib_dep],
  c_args: ['-DPLAINROOT_CLI_VERSION="' + meson.project_version() + '"'],
  install: true,
)
