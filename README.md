# plainroot-cli

`plainroot-cli` provides `plainroot-ctl`, the command-line entry point for
PlainrootDE desktop operations. It reads and updates supported settings through
the typed `plainroot-settings-client` API; it does not access the settings
database or make D-Bus calls directly. Consumer commands should call their
owning typed operation APIs through CLI adapters. Consumer apps and services
must not depend on `plainroot-ctl`.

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
read and print the current values of exactly `active-theme`, `color-scheme`,
and `default-output`; this requires the settings service. The service returns
these three values as one snapshot. Per-output wallpaper assignments use the
separate `wallpaper` commands; there is no command to enumerate every assigned
output yet.

Currently, data commands accept `--json` before the command name for JSON
output. The command position and error-path behavior are being standardized;
see the [CLI and consumer integration roadmap](https://github.com/LineageWorks/plainroot-docs/blob/main/plainroot-cli-roadmap.md).

`wallpaper clear` removes the saved assignment for that output, allowing
wallpaperd to use its configured fallback. Output names are stable Wayland
names such as `eDP-1`. Setting a wallpaper requires an absolute path.

Command arguments that are passed to settingsd must be valid UTF-8. Stable
output names follow the service's ASCII identifier rules and are limited to
255 bytes.

Text output is the default. `--json` emits UTF-8 JSON objects with
`schema_version: 1`; errors go to standard error. Exit codes are `0` for
success, `2` for invalid command arguments, `3` when a session D-Bus client
cannot reach the settings service, and `4` for timeout, permission, storage,
or other operation failures. JSON errors carry stable codes such as
`service_unavailable`, `timeout`, `permission_denied`, and `storage_failure`;
human-readable D-Bus details may vary by environment.

Empty string values represent unset selections: human output shows
`<unset>`, while JSON keeps the value as `""`. Use these commands to clear
selections or wallpaper assignments:

```sh
plainroot-ctl settings set active-theme ""
plainroot-ctl settings set default-output ""
plainroot-ctl wallpaper clear OUTPUT
```

`color-scheme` has no unset value; it accepts `prefer-light`, `prefer-dark`, or
`default`.

The `updated` field in successful set/clear JSON responses means the write
request was accepted. It does not indicate whether the stored value differed
from its previous value. Human output's `Updated` wording has the same meaning.

`wallpaper set` saves a per-output wallpaper assignment; it does not generate
or apply a wallpaper-derived theme and does not confirm that wallpaperd has
displayed the image. Full Appearance operations will be separate commands that
share the same typed implementation as the Appearance GUI.

The service must be available on the current user's session D-Bus. The
installed D-Bus activation service can start `plainroot-settingsd` on demand.

## Build in the PlainrootDE workspace

From `plainroot-desktop`, build the workspace and run the CLI with:

```sh
just build
just run-ctl --help
```

The executable currently links against `plainroot-settings-client`. Its
settings command surface is limited to operations exposed by that typed API;
add service functionality there before adding corresponding CLI behavior. See
the [PlainrootDE CLI and consumer integration roadmap](https://github.com/LineageWorks/plainroot-docs/blob/main/plainroot-cli-roadmap.md)
for the planned command registry, JSON contract, and Appearance integration.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU General
Public License, version 3 or any later version. See [LICENSE](LICENSE).
