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
plainroot-ctl [--json] wallpaper state OUTPUT
plainroot-ctl [--json] wallpaper color OUTPUT #RRGGBB
plainroot-ctl [--json] wallpaper reactive OUTPUT on|off [GAIN]
plainroot-ctl [--json] visualizer get
plainroot-ctl [--json] visualizer set FIELD VALUE [NODE_NAME]
plainroot-ctl [--json] visualizer sources
plainroot-ctl [--json] widgets edit on|off|status
plainroot-ctl [--json] widgets on|off|status
plainroot-ctl [--json] storage list
plainroot-ctl [--json] storage mount VOLUME_ID [--read-only]
plainroot-ctl [--json] storage unmount MOUNT_ID --yes
plainroot-ctl [--json] network list
plainroot-ctl [--json] network connect sftp HOST [--username USER] [--port PORT] [--remote-path PATH]
plainroot-ctl [--json] network disconnect MOUNT_ID --yes
plainroot-ctl [--json] appearance preview --source SOURCE [OPTIONS]
plainroot-ctl [--json] appearance apply --source SOURCE [OPTIONS]
plainroot-ctl [--json] appearance wallpapers [--location all|system|home]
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

The staged Appearance concurrency probe uses PyGObject and starts Settingsd
with a disposable home and private session bus. Pass the stage's `usr`
directory and a directory for its JSON results.

```sh
python3 -B tests/appearance_concurrency_test.py STAGED_PREFIX EVIDENCE_DIR
```

Command discovery, help, version reporting, `settings list` without `--values`,
Appearance preview, wallpaper catalog listing, and `visualizer sources` do not
require settingsd. The source command still requires PipeWire source discovery
to be available. Settings reads and writes, per-output wallpaper commands,
visualizer preference reads and writes, and Appearance apply use the current
session's settings service. Storage commands use the system-bus Storaged
service; network commands use the current user's Networkd service. Storage and
network CLI operations have private-bus integration coverage. Live acceptance
remains open: storage needs an installed Storaged service and a disposable
mount target, while network needs an installed Networkd service and a
disposable SFTP endpoint.

Localized text is provided in English, German, Italian, Russian, Arabic, and Hebrew.
`just run-ctl` uses the workspace `locale` selection and staged build libraries.
JSON success payloads retain schema version 1. Help and metadata have stable
schema-versioned JSON forms, while errors keep machine-readable codes separate
from localized messages. See the
[CLI and consumer integration roadmap](https://github.com/LineageWorks/plainroot-docs/blob/main/plainroot-cli-roadmap.md).

`wallpaper clear` removes the saved assignment for that output, allowing the
current wallpaperd configuration to supply its fallback. Output names are
stable Wayland names such as `eDP-1`. Setting an image requires an absolute
path. `wallpaper state OUTPUT` reports whether the output uses an image, a
solid color, or has no assignment, along with its brightness-reactivity state
and independent effect gain. `wallpaper color` stores a solid `#RRGGBB` color.
`wallpaper reactive` changes only brightness reactivity and, when supplied,
its gain; both commands preserve the output's existing image/color assignment.

The `visualizer` commands manage session-global preferences for the separate
audio-reactive overlay. `visualizer set` updates one field while retaining the
other settings. Fields are `enabled` (`on`/`off` or `true`/`false`), `output`
(a stable Wayland output name or `default`), `source` (`default`, or `input`
and `output-monitor` followed by a stable PipeWire `node.name`), `view`
(`bars`, `wave`, `wave_line`, or `spectrum_waves`), `gain` (0–10),
`accent-color` (`default` or `#RRGGBB`), and `bar-count` (1–1024). Use
`visualizer sources` to discover explicit input and output-monitor sources;
the selected node name is the stable value to pass to `visualizer set source`.
The default source follows the system's default output monitor and does not
need a node name.

`widgets edit on` and `off` open and close the placement editor for the
running `plainroot-pluginsd` host. `widgets edit status` queries the current
mode. With `--json`, these commands return `schema_version` and `enabled`.
Use `widgets on` and `off` to show or hide all configured widgets in the
running host. Turning widgets off also closes the editor. The saved layout
is used again when widgets are turned on.

Command arguments that are passed to settingsd must be valid UTF-8. Stable
output names follow the service's ASCII identifier rules and are limited to
255 bytes.

Text output is the default. `--json` emits UTF-8 JSON objects with
`schema_version: 1`; errors go to standard error. Exit codes are `0` for
success, `2` for invalid command arguments, `3` when a session D-Bus client
cannot reach a required service, and `4` for timeout, permission, storage,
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

The `storage` commands use `plainroot-storage-client`, not D-Bus calls from the
CLI. `storage list` prints the current volume and mount snapshot. Opaque volume
and mount IDs are encoded as hexadecimal bytes so they can be passed to
`storage mount` or `storage unmount`; fetch a fresh list instead of treating an
ID as permanent. Mount requests go through Storaged authorization and support
the service's local-filesystem policy. `--read-only` requests a read-only
mount. Unmount always requests a normal unmount; `--yes` is required, and the
CLI never requests forced or lazy unmounting. Storage operations require the
installed system-bus Storaged service and may prompt for authorization.

`storage list --json` returns schema version 1 with `revision`, `partial`,
`volumes`, and `mounts`. Volume records contain hex `id` and `block_device_id`,
`label`, `filesystem`, `device_node`, `mounted`, and `read_only`. Mount records
contain hex `id`, `target`, `filesystem`, `read_only`, and `network`. A partial
snapshot is displayed but cannot be used to start a mount operation. Successful
mount and unmount JSON responses contain `operation`, `operation_id`, and the
terminal `state`. Timeout or lost-reply errors use `outcome_unknown` so callers
refresh storage before retrying. When the service returned an operation ID,
the error also includes that `operation_id` for follow-up.

The `network` commands use `plainroot-storage-network-client` and the current
user's `plainroot-networkd` service. `network list` shows managed SFTP mounts.
`network connect sftp HOST` starts an SSHFS mount; `--username` defaults to the
local SSH account, `--port` defaults to 22, and `--remote-path` defaults to
`/`. Network mount and operation IDs are printed as hex-encoded bytes and can
be copied back to `network disconnect MOUNT_ID --yes`. Disconnect requires
confirmation and requests a normal unmount. JSON responses include a revision
and mount records for listing, or the operation ID, terminal state, error
category, and mount details for connect/disconnect. If the operation result
cannot be confirmed, the CLI reports `outcome_unknown`; list network mounts
before retrying. Networkd requires strict SSH host-key verification and
noninteractive SSH authentication; add the server key to `known_hosts` and
ensure an SSH key or agent is available before connecting. The CLI does not
disable host-key checking or request passwords interactively.

The optional Appearance command group calls the same headless operations API as
the Appearance application. `appearance preview` decodes a wallpaper when
needed and prints a generated semantic theme snapshot without changing settings
or opening a window. Its JSON `colors` object contains Material semantic color
roles as `#RRGGBBAA` strings. `appearance apply` writes the generated theme
artifacts and commits the selected theme and color scheme through settingsd. It
does not start wallpaperd or a compositor.

Select `nord`, `solarized`, or `wallpaper` with `--source`. Wallpaper source
requires `--wallpaper ABS_PATH`. For wallpaper apply, `--output OUTPUT` selects
the target explicitly; when omitted, the command uses the saved `default-output`
setting and fails if none is configured. Built-in palettes do not assign a
wallpaper. Defaults are the dark variant, default style profile, and balanced
wallpaper extraction strategy. Variants are `light` or `dark`; profiles are
`default`, `retro`, `modern`, or `compact`; wallpaper strategies are `balanced`,
`dominant`, and `vivid`.

The Appearance command group is a Meson feature. Workspace builds enable it
after building `plainroot-appearance` and `plainroot-image`. Independent builds
can use `-Dappearance_cli=disabled` to build the base CLI without those optional
libraries. The command names remain discoverable in that build and report a
`capability_unavailable` error when invoked.

```sh
plainroot-ctl --json appearance preview --source nord --variant dark
plainroot-ctl appearance apply --source wallpaper \
  --wallpaper /absolute/path/to/wallpaper.jpg --output eDP-1 --variant dark
```

Preview JSON uses the `appearance.preview` operation and includes the selected
source, profile, variant, palette strategy, wallpaper content ID, and complete
semantic color-role map. Apply JSON uses `appearance.apply`, reports the theme
ID, optional output, and per-target statuses (`not_attempted`, `succeeded`,
`failed`, or `not_requested`). A failure includes the stable error code and
localized message in the standard error object. Built-in palette applications
report `output: null`; wallpaper applications report the explicit or saved
default output.

When Appearance supplies a diagnostic for a failed export or settings
operation, the CLI includes it in the error message. JSON retains the
existing fields and stable error codes.

`appearance wallpapers` lists images discovered in the Appearance wallpaper
catalog. It defaults to all catalog locations. `--location system` searches
`/usr/share/backgrounds`;
`--location home` searches `$HOME/Pictures`, `$XDG_PICTURES_DIR`, and the
optional `$PLAINROOT_APPEARANCE_WALLPAPER_DIR`. JSON reports each path, display
label, and its `home` or `system` location. Manually assigned images outside
these catalog directories are not included. The standalone
`plainroot-appearance wallpapers` command provides the same headless catalog
listing through the Appearance application.

```sh
plainroot-ctl appearance wallpapers
plainroot-ctl appearance wallpapers --location home
plainroot-ctl --json appearance wallpapers --location system
```

The `updated` field in successful set/clear JSON responses means the write
request was accepted. It does not indicate whether the stored value differed
from its previous value. Human output's `Updated` wording has the same meaning.

`wallpaper set` saves a per-output wallpaper assignment; it does not generate
or apply a wallpaper-derived theme and does not confirm that wallpaperd has
displayed the image. Appearance preview and apply share the typed operations
API used by the Appearance GUI.

`plainroot-settingsd` is available on the current user's session D-Bus. Its
installed D-Bus activation service can start it on demand.

## Desktop notifications

```sh
plainroot-ctl notify send 'Backup complete' 'Your files are up to date.'
plainroot-ctl --json notify send --urgency low --expire-time 3000 'Update available'
plainroot-ctl notify send --app-name 'Backup Service' --desktop-entry org.example.Backup 'Backup complete'
plainroot-ctl notify close 42
```

`notify send --print-id` prints the notification ID for scripts.
Use `--replace-id ID` to update an active notification. The commands work with
the current session's freedesktop notification server.

## Build in the PlainrootDE workspace

From `plainroot-desktop`, build the workspace and run the CLI with:

```sh
just build
just run-ctl --help
```

The executable links against `plainroot-settings-client`, `plainroot-audio`,
`plainroot-storage-client`, `plainroot-storage-network-client`, and
`plainroot-i18n`. Settings, storage, and network command
surfaces are limited to operations exposed by their typed client APIs; add
service functionality there before adding corresponding CLI behavior. See the
[PlainrootDE CLI and consumer integration roadmap](https://github.com/LineageWorks/plainroot-docs/blob/main/plainroot-cli-roadmap.md)
for the JSON contract and Appearance integration.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU General
Public License, version 3 or any later version. See [LICENSE](LICENSE).

## GitHub repositories

With `-Dauth_cli=enabled`, list the 30 most recently updated repositories
visible to a GitHub PAT profile already saved in the desktop keyring.

```sh
plainroot-ctl auth github repos default
plainroot-ctl --json auth github repos default
```

The command requests a typed read-only operation through Plainroot Auth and
reports a locked, unavailable, or missing credential separately. Its output
contains only repository names.

To enroll an OAuth profile with a GitHub App that has device flow enabled,
supply its public client ID and follow the browser instructions. Then select
the OAuth profile explicitly when listing repositories.

```sh
plainroot-ctl auth github sign-in work PUBLIC_GITHUB_APP_CLIENT_ID
plainroot-ctl --json auth github status work --oauth
plainroot-ctl --json auth github repos work --oauth
```

The command stores the refresh grant in the desktop keyring. The status
command reads the saved profile locally, including its verified account ID
and refresh expiry. Provider access is checked when running a provider operation. If a refresh
outcome cannot be recovered, sign in again using the same profile name.

Use `plainroot-ctl auth github remove work --oauth --yes` to remove the local
OAuth profile. For provider-side revocation, remove the authorization from your
GitHub account settings.
