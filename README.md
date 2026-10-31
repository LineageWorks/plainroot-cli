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
plainroot-ctl [--json] describe [COMMAND...]
plainroot-ctl [--json] help [COMMAND...]
plainroot-ctl [--json] --version
plainroot-ctl [--json] settings list
plainroot-ctl [--json] settings list --values
plainroot-ctl [--json] settings get active-theme|color-scheme|default-output
plainroot-ctl [--json] settings set active-theme|color-scheme|default-output VALUE
plainroot-ctl [--json] wallpaper get OUTPUT
plainroot-ctl [--json] wallpaper set OUTPUT ABS_PATH
plainroot-ctl [--json] wallpaper clear OUTPUT
```

`list` prints the command tree. `describe` returns registry metadata, including
argument types, choices, options, and descriptions. `help` shows general or
command-scoped help. Both work without settingsd. The `--help`/`-h` and `--json`
options may appear before or after the command. `settings list` prints the
setting keys supported by the current typed settings-client API. Add `--values` to
read and print the current values of exactly `active-theme`, `color-scheme`,
and `default-output`; this requires the settings service. The service returns
these three values as one snapshot. Per-output wallpaper assignments use the
separate `wallpaper` commands; there is no command to enumerate every assigned
output yet.

Localized text is provided in English, German, Russian, Arabic, and Hebrew.
`just run-ctl` uses the workspace `locale` selection and staged build libraries.
JSON success payloads retain schema version 1. Help and metadata have stable
schema-versioned JSON forms, while errors keep machine-readable codes separate
from localized messages. See the
[CLI and consumer integration roadmap](https://github.com/LineageWorks/plainroot-docs/blob/main/plainroot-cli-roadmap.md).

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
their `message` is localized and intentionally describes the failure category
without exposing environment-specific D-Bus text. The JSON error shape is
shown here:

```json
{"schema_version":1,"error":{"code":"...","message":"..."}}
```

JSON command discovery retains the `{"schema_version":1,"commands":[...]}`
envelope. `list` keeps its array of command syntax strings; `describe` returns
command objects with `path`, `usage`, `summary`, `description`, `arguments`,
and `options`. `help` returns a versioned object with `usage` and `commands`.
Argument metadata includes a stable name and type, required status, localized
description, and any fixed choices. Existing settings and wallpaper success
payloads keep their version 1 shapes.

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

The executable links against `plainroot-settings-client` and `plainroot-i18n`.
Its settings command surface is limited to operations exposed by the typed
settings API; add service functionality there before adding corresponding CLI
behavior. See the
[PlainrootDE CLI and consumer integration roadmap](https://github.com/LineageWorks/plainroot-docs/blob/main/plainroot-cli-roadmap.md)
for the JSON contract and Appearance integration.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU General
Public License, version 3 or any later version. See [LICENSE](LICENSE).
