# plainroot-cli

`plainroot-cli` provides `plainroot-ctl`, a command-line client for PlainrootDE
services. The initial release reads and updates settings through the typed
`plainroot-settings-client` API. It does not access the settings database or
make D-Bus calls directly.

## Commands

```text
plainroot-ctl [--json] list
plainroot-ctl [--json] settings list
plainroot-ctl [--json] settings list --values
plainroot-ctl [--json] settings get active-theme|color-scheme|default-output
plainroot-ctl [--json] settings set active-theme|color-scheme|default-output VALUE
plainroot-ctl [--json] wallpaper get OUTPUT
plainroot-ctl [--json] wallpaper set OUTPUT ABSOLUTE_PATH
plainroot-ctl [--json] wallpaper clear OUTPUT
```

`list` prints the supported command tree. `settings list` prints the setting
keys supported by the current typed settings-client API. Add `--values` to
read and print each key's current value; this requires the settings service.
Data commands accept `--json` before the command name for JSON output.

`wallpaper clear` removes the saved assignment for that output, allowing
wallpaperd to use its configured fallback. Output names are stable Wayland
names such as `eDP-1`. Setting a wallpaper requires an absolute path.

Text output is the default. `--json` emits UTF-8 JSON objects with
`schema_version: 1`; errors go to standard error. Exit codes are `0` for
success, `2` for invalid command arguments, `3` when the session settings
service cannot be reached, and `4` when a service operation fails.

The service must be available on the current user's session D-Bus. The
installed D-Bus activation service can start `plainroot-settingsd` on demand.

## Build in the PlainrootDE workspace

From `plainroot-desktop`, build the workspace and run the CLI with:

```sh
just build
just run-ctl --help
```

The executable links against `plainroot-settings-client`. Its current command
surface is limited to operations already exposed by that typed API; additional
settings commands should be added to the client API before they are added here.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU General
Public License, version 3 or any later version. See [LICENSE](LICENSE).
