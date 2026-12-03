#include "commands.h"

#include <glib.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const char *const setting_key_choices[] = {
    "active-theme", "color-scheme", "default-output",
};

static const cli_argument_metadata describe_arguments[] = {
    {"COMMAND...", "command-path", CLI_N("Command path to describe."), NULL, 0,
     false},
};
static const cli_argument_metadata setting_key_argument[] = {
    {"KEY", "enum", CLI_N("Setting key."), setting_key_choices,
     sizeof(setting_key_choices) / sizeof(setting_key_choices[0]), true},
};
static const cli_argument_metadata setting_set_arguments[] = {
    {"KEY", "enum", CLI_N("Setting key."), setting_key_choices,
     sizeof(setting_key_choices) / sizeof(setting_key_choices[0]), true},
    {"VALUE", "string", CLI_N("Value to store. An empty value clears supported selections."),
     NULL, 0, true},
};
static const cli_argument_metadata output_argument[] = {
    {"OUTPUT", "output-name", CLI_N("Stable Wayland output name."), NULL, 0, true},
};
static const cli_argument_metadata wallpaper_set_arguments[] = {
    {"OUTPUT", "output-name", CLI_N("Stable Wayland output name."), NULL, 0, true},
    {"ABS_PATH", "absolute-path", CLI_N("Wallpaper image path."), NULL, 0,
     true},
};
static const char *const wallpaper_reactive_choices[] = {"on", "off"};
static const cli_argument_metadata wallpaper_color_arguments[] = {
    {"OUTPUT", "output-name", CLI_N("Stable Wayland output name."), NULL, 0, true},
    {"COLOR", "color", CLI_N("Solid wallpaper color in #RRGGBB format."), NULL, 0, true},
};
static const cli_argument_metadata wallpaper_reactive_arguments[] = {
    {"OUTPUT", "output-name", CLI_N("Stable Wayland output name."), NULL, 0, true},
    {"STATE", "enum", CLI_N("Enable or disable wallpaper brightness reactivity."),
     wallpaper_reactive_choices,
     sizeof(wallpaper_reactive_choices) / sizeof(wallpaper_reactive_choices[0]), true},
    {"GAIN", "decimal", CLI_N("Optional brightness effect gain from 0 to 10."), NULL, 0, false},
};
static const char *const visualizer_field_choices[] = {
    "enabled", "output", "source", "view", "gain", "accent-color", "bar-count",
};
static const cli_argument_metadata visualizer_set_arguments[] = {
    {"FIELD", "enum", CLI_N("Visualizer preference field."),
     visualizer_field_choices,
     sizeof(visualizer_field_choices) / sizeof(visualizer_field_choices[0]), true},
    {"VALUE", "string", CLI_N("Field value; source accepts default, input, or output-monitor."), NULL, 0, true},
    {"NODE_NAME", "string", CLI_N("Stable PipeWire node.name for an explicit source."), NULL, 0, false},
};
static const char *const widget_edit_choices[] = {"on", "off", "status"};
static const cli_argument_metadata widget_edit_arguments[] = {
    {"STATE", "enum", CLI_N("Enable, disable, or query desktop widget edit mode."),
     widget_edit_choices, sizeof(widget_edit_choices) / sizeof(widget_edit_choices[0]), true},
};
static const cli_option_metadata settings_list_options[] = {
    {"--values", CLI_N("Read the current values of the supported settings."),
     NULL, NULL, NULL, 0, false},
};
static const cli_argument_metadata storage_volume_id_argument[] = {
    {"VOLUME_ID", "hex-id", CLI_N("Opaque volume ID printed by storage list."), NULL, 0, true},
};
static const cli_argument_metadata storage_mount_id_argument[] = {
    {"MOUNT_ID", "hex-id", CLI_N("Opaque mount ID printed by storage list."), NULL, 0, true},
};
static const cli_option_metadata storage_mount_options[] = {
    {"--read-only", CLI_N("Mount the volume read-only."), NULL, NULL, NULL, 0, false},
};
static const cli_option_metadata storage_unmount_options[] = {
    {"--yes", CLI_N("Confirm the unmount operation."), NULL, NULL, NULL, 0, true},
};
static const cli_argument_metadata network_host_argument[] = {
    {"HOST", "hostname", CLI_N("SFTP server host name or address."), NULL, 0, true},
};
static const cli_argument_metadata network_mount_id_argument[] = {
    {"MOUNT_ID", "hex-id", CLI_N("Opaque network mount ID printed by network list."), NULL, 0, true},
};
static const cli_option_metadata network_connect_options[] = {
    {"--username", CLI_N("Remote account name; defaults to the local account."), "USER", "string", NULL, 0, false},
    {"--port", CLI_N("SFTP server port (1-65535)."), "PORT", "port", NULL, 0, false},
    {"--remote-path", CLI_N("Absolute path to mount on the server."), "PATH", "absolute-path", NULL, 0, false},
};
static const cli_option_metadata network_disconnect_options[] = {
    {"--yes", CLI_N("Confirm disconnecting the network mount."), NULL, NULL, NULL, 0, true},
};
static const char *const appearance_source_choices[] = {
    "nord", "solarized", "wallpaper",
};
static const char *const appearance_variant_choices[] = {"light", "dark"};
static const char *const appearance_profile_choices[] = {
    "default", "retro", "modern", "compact",
};
static const char *const appearance_strategy_choices[] = {
    "balanced", "dominant", "vivid",
};
static const char *const appearance_wallpaper_location_choices[] = {
    "all", "system", "home",
};
static const cli_option_metadata appearance_wallpapers_options[] = {
    {"--location", CLI_N("Filter wallpapers by location."), "LOCATION",
     "enum", appearance_wallpaper_location_choices,
     sizeof(appearance_wallpaper_location_choices) /
         sizeof(appearance_wallpaper_location_choices[0]),
     false},
};
static const cli_option_metadata appearance_preview_options[] = {
    {"--source", CLI_N("Palette source: nord, solarized, or wallpaper."),
     "SOURCE", "enum", appearance_source_choices,
     sizeof(appearance_source_choices) / sizeof(appearance_source_choices[0]),
     true},
    {"--wallpaper", CLI_N("Absolute wallpaper image path; required for wallpaper source."),
     "ABS_PATH", "absolute-path", NULL, 0, false},
    {"--variant", CLI_N("Generated color variant."), "VARIANT", "enum",
     appearance_variant_choices,
     sizeof(appearance_variant_choices) / sizeof(appearance_variant_choices[0]),
     false},
    {"--profile", CLI_N("Generated visual style profile."), "PROFILE", "enum",
     appearance_profile_choices,
     sizeof(appearance_profile_choices) / sizeof(appearance_profile_choices[0]),
     false},
    {"--strategy", CLI_N("Wallpaper color extraction strategy."), "STRATEGY",
     "enum", appearance_strategy_choices,
     sizeof(appearance_strategy_choices) / sizeof(appearance_strategy_choices[0]),
     false},
};
static const cli_option_metadata appearance_apply_options[] = {
    {"--source", CLI_N("Palette source: nord, solarized, or wallpaper."),
     "SOURCE", "enum", appearance_source_choices,
     sizeof(appearance_source_choices) / sizeof(appearance_source_choices[0]),
     true},
    {"--wallpaper", CLI_N("Absolute wallpaper image path; required for wallpaper source."),
     "ABS_PATH", "absolute-path", NULL, 0, false},
    {"--variant", CLI_N("Generated color variant."), "VARIANT", "enum",
     appearance_variant_choices,
     sizeof(appearance_variant_choices) / sizeof(appearance_variant_choices[0]),
     false},
    {"--profile", CLI_N("Generated visual style profile."), "PROFILE", "enum",
     appearance_profile_choices,
     sizeof(appearance_profile_choices) / sizeof(appearance_profile_choices[0]),
     false},
    {"--strategy", CLI_N("Wallpaper color extraction strategy."), "STRATEGY",
     "enum", appearance_strategy_choices,
     sizeof(appearance_strategy_choices) / sizeof(appearance_strategy_choices[0]),
     false},
    {"--output", CLI_N("Stable output name; uses the saved default for wallpaper source when omitted."),
     "OUTPUT", "output-name", NULL, 0, false},
};

#if defined(PLAINROOT_CLI_AUTH_ENABLED)
static const cli_argument_metadata auth_profile_arguments[] = {
    {"PROFILE", "profile", CLI_N("Saved GitHub credential profile."), NULL, 0, true},
};
static const cli_argument_metadata auth_sign_in_arguments[] = {
    {"PROFILE", "profile", CLI_N("Saved GitHub credential profile."), NULL, 0, true},
    {"CLIENT_ID", "string", CLI_N("Public client ID of a GitHub App."), NULL, 0, true},
};
static const cli_option_metadata auth_repository_options[] = {
    {"--oauth", CLI_N("Use a GitHub device sign-in profile."), NULL, NULL, NULL, 0, false},
};
static const cli_option_metadata auth_remove_options[] = {
    {"--oauth", CLI_N("Use a GitHub device sign-in profile."), NULL, NULL, NULL, 0, false},
    {"--yes", CLI_N("Confirm local removal of the saved credential."), NULL, NULL, NULL, 0, true},
};
#endif

static const cli_argument_metadata notification_send_arguments[] = {
    {"SUMMARY", "string", CLI_N("Notification summary."), NULL, 0, true},
    {"BODY", "string", CLI_N("Optional notification body."), NULL, 0, false},
};
static const cli_argument_metadata notification_close_arguments[] = {
    {"ID", "decimal-id", CLI_N("Notification ID."), NULL, 0, true},
};
static const char *const notification_urgency_choices[] = {"low", "normal", "critical"};
static const cli_option_metadata notification_send_options[] = {
    {"--app-name", CLI_N("Set the application name."), "NAME", "string", NULL, 0, false},
    {"--desktop-entry", CLI_N("Set the desktop file ID used to look up the application icon."),
     "ID", "string", NULL, 0, false},
    {"--icon", CLI_N("Set the notification icon."), "ICON", "string", NULL, 0, false},
    {"--urgency", CLI_N("Set the notification urgency."), "LEVEL", "enum",
     notification_urgency_choices, 3, false},
    {"--expire-time", CLI_N("Set the timeout in milliseconds."), "MS", "milliseconds", NULL, 0, false},
    {"--replace-id", CLI_N("Replace an active notification."), "ID", "decimal-id", NULL, 0, false},
    {"--print-id", CLI_N("Print the notification ID."), NULL, NULL, NULL, 0, false},
};

static const cli_command commands[] = {
    {"list", "plainroot-ctl [--json] list", CLI_N("List available commands."),
     CLI_N("List commands and their summaries without connecting to settingsd."),
     NULL, 0, NULL, 0, CLI_COMMAND_LIST},
    {"describe", "plainroot-ctl [--json] describe [COMMAND...]",
     CLI_N("Show command metadata."),
     CLI_N("Show command paths, argument types, choices, options, and descriptions."),
     describe_arguments, 1, NULL, 0, CLI_COMMAND_DESCRIBE},
    {"help", "plainroot-ctl [--json] help [COMMAND...]",
     CLI_N("Show command help."),
     CLI_N("Show general help or help for a command or command group."),
     describe_arguments, 1, NULL, 0, CLI_COMMAND_HELP},
    {"--version", "plainroot-ctl [--json] --version",
     CLI_N("Show the client version."), CLI_N("Print the plainroot-ctl version."),
     NULL, 0, NULL, 0, CLI_COMMAND_VERSION},
    {"settings list", "plainroot-ctl [--json] settings list [--values]",
     CLI_N("List supported settings."),
     CLI_N("List the supported setting keys, or read their current values."),
     NULL, 0, settings_list_options,
     sizeof(settings_list_options) / sizeof(settings_list_options[0]),
     CLI_COMMAND_SETTINGS_LIST},
    {"settings get", "plainroot-ctl [--json] settings get KEY",
     CLI_N("Read a setting."), CLI_N("Read one supported setting value."),
     setting_key_argument,
     sizeof(setting_key_argument) / sizeof(setting_key_argument[0]),
     NULL, 0, CLI_COMMAND_SETTINGS_GET},
    {"settings set", "plainroot-ctl [--json] settings set KEY VALUE",
     CLI_N("Update a setting."), CLI_N("Store one supported setting value."),
     setting_set_arguments,
     sizeof(setting_set_arguments) / sizeof(setting_set_arguments[0]),
     NULL, 0, CLI_COMMAND_SETTINGS_SET},
    {"wallpaper get", "plainroot-ctl [--json] wallpaper get OUTPUT",
     CLI_N("Read an output wallpaper."),
     CLI_N("Read the saved wallpaper assignment for one output."),
     output_argument,
     sizeof(output_argument) / sizeof(output_argument[0]),
     NULL, 0, CLI_COMMAND_WALLPAPER_GET},
    {"wallpaper set", "plainroot-ctl [--json] wallpaper set OUTPUT ABS_PATH",
     CLI_N("Set an output wallpaper."),
     CLI_N("Save an absolute wallpaper path for one output."),
     wallpaper_set_arguments,
     sizeof(wallpaper_set_arguments) / sizeof(wallpaper_set_arguments[0]),
     NULL, 0, CLI_COMMAND_WALLPAPER_SET},
    {"wallpaper clear", "plainroot-ctl [--json] wallpaper clear OUTPUT",
     CLI_N("Clear an output wallpaper."),
     CLI_N("Remove the saved wallpaper assignment for one output."),
     output_argument,
     sizeof(output_argument) / sizeof(output_argument[0]),
     NULL, 0, CLI_COMMAND_WALLPAPER_CLEAR},
    {"wallpaper state", "plainroot-ctl [--json] wallpaper state OUTPUT",
     CLI_N("Read a complete output wallpaper state."),
     CLI_N("Read image or solid-color assignment and brightness reactivity."),
     output_argument, sizeof(output_argument) / sizeof(output_argument[0]),
     NULL, 0, CLI_COMMAND_WALLPAPER_STATE},
    {"wallpaper color", "plainroot-ctl [--json] wallpaper color OUTPUT #RRGGBB",
     CLI_N("Set an output to a solid wallpaper color."),
     CLI_N("Save a solid color while preserving brightness-reactivity settings."),
     wallpaper_color_arguments,
     sizeof(wallpaper_color_arguments) / sizeof(wallpaper_color_arguments[0]),
     NULL, 0, CLI_COMMAND_WALLPAPER_COLOR},
    {"wallpaper reactive", "plainroot-ctl [--json] wallpaper reactive OUTPUT on|off [GAIN]",
     CLI_N("Set wallpaper brightness reactivity."),
     CLI_N("Enable or disable the effect and optionally set its independent gain."),
     wallpaper_reactive_arguments,
     sizeof(wallpaper_reactive_arguments) / sizeof(wallpaper_reactive_arguments[0]),
     NULL, 0, CLI_COMMAND_WALLPAPER_REACTIVE},
    {"visualizer get", "plainroot-ctl [--json] visualizer get",
     CLI_N("Read visualizer overlay settings."),
     CLI_N("Read the session-global audio-reactive overlay preferences."),
     NULL, 0, NULL, 0, CLI_COMMAND_VISUALIZER_GET},
    {"visualizer set", "plainroot-ctl [--json] visualizer set FIELD VALUE [NODE_NAME]",
     CLI_N("Update one visualizer overlay setting."),
     CLI_N("Update one preference without replacing unrelated settings."),
     visualizer_set_arguments,
     sizeof(visualizer_set_arguments) / sizeof(visualizer_set_arguments[0]),
     NULL, 0, CLI_COMMAND_VISUALIZER_SET},
    {"visualizer sources", "plainroot-ctl [--json] visualizer sources",
     CLI_N("List available audio sources."),
     CLI_N("Discover PipeWire inputs and output monitors with stable node names."),
     NULL, 0, NULL, 0, CLI_COMMAND_VISUALIZER_SOURCES},
    {"widgets edit", "plainroot-ctl [--json] widgets edit STATE",
     CLI_N("Control desktop widget edit mode."),
     CLI_N("Edit the position and size of widgets in the running desktop session."),
     widget_edit_arguments, 1, NULL, 0, CLI_COMMAND_WIDGETS_EDIT},
    {"widgets on", "plainroot-ctl [--json] widgets on",
     CLI_N("Show desktop widgets."), CLI_N("Show all configured widgets using the saved layout."),
     NULL, 0, NULL, 0, CLI_COMMAND_WIDGETS_ON},
    {"widgets off", "plainroot-ctl [--json] widgets off",
     CLI_N("Hide desktop widgets."), CLI_N("Hide all widgets and leave edit mode, keeping the saved layout."),
     NULL, 0, NULL, 0, CLI_COMMAND_WIDGETS_OFF},
    {"widgets status", "plainroot-ctl [--json] widgets status",
     CLI_N("Show whether desktop widgets are enabled."), CLI_N("Read visibility from the running widget host."),
     NULL, 0, NULL, 0, CLI_COMMAND_WIDGETS_STATUS},
    {"storage list", "plainroot-ctl [--json] storage list",
     CLI_N("List storage volumes and mounts."),
     CLI_N("Show the current storage snapshot, including copyable opaque IDs."),
     NULL, 0, NULL, 0, CLI_COMMAND_STORAGE_LIST},
    {"storage mount", "plainroot-ctl [--json] storage mount VOLUME_ID [--read-only]",
     CLI_N("Mount a local storage volume."),
     CLI_N("Request an authorized mount through the storage service and wait for its result."),
     storage_volume_id_argument, 1, storage_mount_options,
     sizeof(storage_mount_options) / sizeof(storage_mount_options[0]),
     CLI_COMMAND_STORAGE_MOUNT},
    {"storage unmount", "plainroot-ctl [--json] storage unmount MOUNT_ID --yes",
     CLI_N("Unmount a storage mount."),
     CLI_N("Request a normal authorized unmount; confirmation is required."),
     storage_mount_id_argument, 1, storage_unmount_options,
     sizeof(storage_unmount_options) / sizeof(storage_unmount_options[0]),
     CLI_COMMAND_STORAGE_UNMOUNT},
    {"network list", "plainroot-ctl [--json] network list",
     CLI_N("List managed network mounts."),
     CLI_N("Show SFTP mounts managed by the current user's Networkd service."),
     NULL, 0, NULL, 0, CLI_COMMAND_NETWORK_LIST},
    {"network connect sftp", "plainroot-ctl [--json] network connect sftp HOST [OPTIONS]",
     CLI_N("Connect an SFTP location."),
     CLI_N("Create a managed SSHFS mount using the current user's Networkd service."),
     network_host_argument, 1, network_connect_options,
     sizeof(network_connect_options) / sizeof(network_connect_options[0]),
     CLI_COMMAND_NETWORK_CONNECT_SFTP},
    {"network disconnect", "plainroot-ctl [--json] network disconnect MOUNT_ID --yes",
     CLI_N("Disconnect a managed network mount."),
     CLI_N("Normally unmount a network location managed by Networkd; confirmation is required."),
     network_mount_id_argument, 1, network_disconnect_options,
     sizeof(network_disconnect_options) / sizeof(network_disconnect_options[0]),
     CLI_COMMAND_NETWORK_DISCONNECT},
#if defined(PLAINROOT_CLI_AUTH_ENABLED)
    {"auth github repos", "plainroot-ctl [--json] auth github repos PROFILE [--oauth]",
     CLI_N("List recently updated GitHub repositories."),
     CLI_N("Show up to 30 repositories visible to the saved GitHub profile."),
     auth_profile_arguments, 1, auth_repository_options, 1, CLI_COMMAND_AUTH_GITHUB_REPOS},
    {"auth github status", "plainroot-ctl [--json] auth github status PROFILE [--oauth]",
     CLI_N("Inspect a saved GitHub profile."),
     CLI_N("Read the credential state and any verified account ID from the local keyring."),
     auth_profile_arguments, 1, auth_repository_options, 1, CLI_COMMAND_AUTH_GITHUB_STATUS},
    {"auth github sign-in", "plainroot-ctl [--json] auth github sign-in PROFILE CLIENT_ID",
     CLI_N("Sign in to GitHub using a device code."),
     CLI_N("Verify a GitHub account and save its authorization in the desktop keyring."),
     auth_sign_in_arguments, 2, NULL, 0, CLI_COMMAND_AUTH_GITHUB_SIGN_IN},
    {"auth github remove", "plainroot-ctl [--json] auth github remove PROFILE --yes [--oauth]",
     CLI_N("Remove a saved GitHub credential."),
     CLI_N("Remove the selected GitHub credential from the desktop keyring."),
     auth_profile_arguments, 1, auth_remove_options, 2, CLI_COMMAND_AUTH_GITHUB_REMOVE},
#endif
    {"notify send", "plainroot-ctl [--json] notify send [OPTIONS] SUMMARY [BODY]",
     CLI_N("Send a desktop notification."),
     CLI_N("Send a message through the session notification service."),
     notification_send_arguments, 2, notification_send_options, 6, CLI_COMMAND_NOTIFY_SEND},
    {"notify close", "plainroot-ctl [--json] notify close ID",
     CLI_N("Close a desktop notification."),
     CLI_N("Dismiss a notification by its ID."),
     notification_close_arguments, 1, NULL, 0, CLI_COMMAND_NOTIFY_CLOSE},
    {"appearance preview",
     "plainroot-ctl [--json] appearance preview --source SOURCE [OPTIONS]",
     CLI_N("Preview a generated appearance."),
     CLI_N("Generate a theme snapshot without applying it or contacting settingsd."),
     NULL, 0, appearance_preview_options,
     sizeof(appearance_preview_options) / sizeof(appearance_preview_options[0]),
     CLI_COMMAND_APPEARANCE_PREVIEW},
    {"appearance apply",
     "plainroot-ctl [--json] appearance apply --source SOURCE [OPTIONS]",
     CLI_N("Apply a generated appearance."),
     CLI_N("Generate theme files and update settingsd without opening a window."),
     NULL, 0, appearance_apply_options,
     sizeof(appearance_apply_options) / sizeof(appearance_apply_options[0]),
     CLI_COMMAND_APPEARANCE_APPLY},
    {"appearance wallpapers",
     "plainroot-ctl [--json] appearance wallpapers [--location all|system|home]",
     CLI_N("List available wallpapers."),
     CLI_N("List wallpapers discovered in home or system locations."),
     NULL, 0, appearance_wallpapers_options,
     sizeof(appearance_wallpapers_options) /
         sizeof(appearance_wallpapers_options[0]),
     CLI_COMMAND_APPEARANCE_WALLPAPERS},
};

size_t cli_command_count(void) {
  return sizeof(commands) / sizeof(commands[0]);
}

const cli_command *cli_command_at(size_t index) {
  return index < cli_command_count() ? &commands[index] : NULL;
}

static bool path_matches_words(const char *path, int word_count,
                               char *const argv[]) {
  const char *cursor = path;
  for (int index = 0; index < word_count; index++) {
    while (*cursor == ' ') cursor++;
    if (*cursor == '\0') return false;
    const char *end = strchr(cursor, ' ');
    const size_t length = end == NULL ? strlen(cursor) : (size_t)(end - cursor);
    if (strlen(argv[index]) != length || memcmp(cursor, argv[index], length) != 0)
      return false;
    cursor += length;
  }
  return true;
}

static size_t path_word_count(const char *path) {
  size_t count = 0;
  bool in_word = false;
  for (const char *cursor = path; *cursor != '\0'; cursor++) {
    if (*cursor == ' ') {
      in_word = false;
    } else if (!in_word) {
      count++;
      in_word = true;
    }
  }
  return count;
}

const cli_command *cli_command_match(int argc, char *const argv[],
                                     size_t *matched_words) {
  const cli_command *match = NULL;
  size_t match_words = 0;
  for (size_t index = 0; index < cli_command_count(); index++) {
    const cli_command *candidate = &commands[index];
    const size_t candidate_words = path_word_count(candidate->path);
    if (candidate_words > (size_t)argc || candidate_words < match_words)
      continue;
    if (path_matches_words(candidate->path, (int)candidate_words, argv)) {
      match = candidate;
      match_words = candidate_words;
    }
  }
  if (matched_words != NULL) *matched_words = match_words;
  return match;
}

bool cli_command_query_valid(int argc, char *const argv[]) {
  if (argc == 0) return true;
  for (size_t index = 0; index < cli_command_count(); index++) {
    const cli_command *candidate = &commands[index];
    const size_t words = path_word_count(candidate->path);
    if ((size_t)argc <= words && path_matches_words(candidate->path, argc, argv))
      return true;
  }
  return false;
}

bool cli_command_path_matches_query(const cli_command *command, int argc,
                                    char *const argv[]) {
  if (command == NULL || argc < 0 ||
      (size_t)argc > path_word_count(command->path))
    return false;
  if (argc == 0) return true;
  return path_matches_words(command->path, argc, argv);
}

static bool value_matches(const char *type, const char *const *choices,
                          size_t choice_count, const char *value) {
  if (type != NULL && strcmp(type, "port") == 0) {
    if (value[0] == '\0') return false;
    for (const unsigned char *cursor = (const unsigned char *)value;
         *cursor != '\0'; cursor++)
      if (*cursor < '0' || *cursor > '9') return false;
    char *end = NULL;
    const unsigned long port = strtoul(value, &end, 10);
    return end != value && *end == '\0' && port >= 1 && port <= 65535;
  }
  if (type != NULL && strcmp(type, "absolute-path") == 0)
    return value[0] == '/';
  if (type != NULL && strcmp(type, "color") == 0) {
    if (strlen(value) != 7 || value[0] != '#') return false;
    for (size_t index = 1; index < 7; index++)
      if (!((value[index] >= '0' && value[index] <= '9') ||
            (value[index] >= 'a' && value[index] <= 'f') ||
            (value[index] >= 'A' && value[index] <= 'F')))
        return false;
    return true;
  }
  if (type != NULL && strcmp(type, "decimal") == 0) {
    if (value[0] == '\0') return false;
    char *end = NULL;
    const double parsed = g_ascii_strtod(value, &end);
    return end != value && *end == '\0' && isfinite(parsed) &&
           parsed >= 0.0 && parsed <= 10.0;
  }
  if (type != NULL && strcmp(type, "hex-id") == 0) {
    const size_t length = strlen(value);
    if (length == 0 || length > 512 || (length % 2) != 0) return false;
    for (const unsigned char *cursor = (const unsigned char *)value;
         *cursor != '\0'; cursor++)
      if (!((*cursor >= '0' && *cursor <= '9') ||
            (*cursor >= 'a' && *cursor <= 'f') ||
            (*cursor >= 'A' && *cursor <= 'F')))
        return false;
    return true;
  }
  if (type != NULL && strcmp(type, "output-name") == 0) {
    const size_t length = strlen(value);
    if (length == 0 || length > 255) return false;
    for (const unsigned char *cursor = (const unsigned char *)value;
         *cursor != '\0'; cursor++)
      if (!((*cursor >= 'A' && *cursor <= 'Z') ||
            (*cursor >= 'a' && *cursor <= 'z') ||
            (*cursor >= '0' && *cursor <= '9') || *cursor == '-' ||
            *cursor == '_' || *cursor == '.' || *cursor == ':'))
        return false;
  }
  if (choice_count > 0) {
    for (size_t index = 0; index < choice_count; index++)
      if (strcmp(value, choices[index]) == 0) return true;
    return false;
  }
  return true;
}

static bool argument_matches(const cli_argument_metadata *argument,
                             const char *value) {
  return value_matches(argument->type, argument->choices,
                       argument->choice_count, value);
}

static const cli_option_metadata *find_option(const cli_command *command,
                                               const char *name,
                                               size_t *option_index) {
  for (size_t index = 0; index < command->option_count; index++) {
    if (strcmp(name, command->options[index].name) == 0) {
      if (option_index != NULL) *option_index = index;
      return &command->options[index];
    }
  }
  return NULL;
}

bool cli_command_arguments_valid(const cli_command *command, int argc,
                                 char *const argv[]) {
  if (command == NULL || argc < 0) return false;
  if (command->action == CLI_COMMAND_DESCRIBE ||
      command->action == CLI_COMMAND_HELP)
    return cli_command_query_valid(argc, argv);

  bool *option_seen = command->option_count == 0
                          ? NULL
                          : calloc(command->option_count, sizeof(bool));
  if (command->option_count > 0 && option_seen == NULL) return false;
  size_t positional_count = 0;
  for (int index = 0; index < argc; index++) {
    size_t option_index = 0;
    const cli_option_metadata *option =
        find_option(command, argv[index], &option_index);
    if (option == NULL) {
      positional_count++;
      continue;
    }
    if (option_seen[option_index]) {
      free(option_seen);
      return false;
    }
    option_seen[option_index] = true;
    if (option->value_name != NULL) {
      if (index + 1 >= argc ||
          !value_matches(option->value_type, option->choices,
                         option->choice_count, argv[index + 1])) {
        free(option_seen);
        return false;
      }
      index++;
    }
  }
  size_t required_count = 0;
  for (size_t index = 0; index < command->argument_count; index++)
    if (command->arguments[index].required) required_count++;
  if (positional_count < required_count ||
      positional_count > command->argument_count) {
    free(option_seen);
    return false;
  }
  for (size_t index = 0; index < command->option_count; index++) {
    if (command->options[index].required && !option_seen[index]) {
      free(option_seen);
      return false;
    }
  }
  size_t argument_index = 0;
  for (int index = 0; index < argc; index++) {
    const cli_option_metadata *option = find_option(command, argv[index], NULL);
    if (option != NULL) {
      if (option->value_name != NULL) index++;
      continue;
    }
    if (!argument_matches(&command->arguments[argument_index++], argv[index])) {
      free(option_seen);
      return false;
    }
  }
  for (; argument_index < command->argument_count; argument_index++) {
    if (command->arguments[argument_index].required) {
      free(option_seen);
      return false;
    }
  }
  free(option_seen);
  return true;
}

bool cli_command_needs_service(const cli_command *command, int argc,
                               char *const argv[]) {
  if (command == NULL) return false;
  switch (command->action) {
    case CLI_COMMAND_SETTINGS_LIST:
      for (int index = 0; index < argc; index++)
        if (strcmp(argv[index], "--values") == 0) return true;
      return false;
    case CLI_COMMAND_SETTINGS_GET:
    case CLI_COMMAND_SETTINGS_SET:
    case CLI_COMMAND_WALLPAPER_GET:
    case CLI_COMMAND_WALLPAPER_SET:
    case CLI_COMMAND_WALLPAPER_CLEAR:
    case CLI_COMMAND_WALLPAPER_STATE:
    case CLI_COMMAND_WALLPAPER_COLOR:
    case CLI_COMMAND_WALLPAPER_REACTIVE:
    case CLI_COMMAND_VISUALIZER_GET:
    case CLI_COMMAND_VISUALIZER_SET:
      return true;
    case CLI_COMMAND_APPEARANCE_APPLY:
#if defined(PLAINROOT_CLI_APPEARANCE_ENABLED)
      return true;
#else
      return false;
#endif
    default:
      return false;
  }
}

int cli_execute_command(plainroot_settings_client *client,
                        const cli_command *command, int argc,
                        char *const argv[], cli_output_format format) {
  if (command == NULL) return CLI_EXIT_USAGE;
  switch (command->action) {
    case CLI_COMMAND_LIST:
      cli_print_command_list(format);
      return CLI_EXIT_OK;
    case CLI_COMMAND_DESCRIBE:
      cli_print_command_description(format, argc, argv);
      return CLI_EXIT_OK;
    case CLI_COMMAND_HELP:
      cli_print_command_help(format, argc, argv);
      return CLI_EXIT_OK;
    case CLI_COMMAND_VERSION:
      cli_print_version(format);
      return CLI_EXIT_OK;
    case CLI_COMMAND_SETTINGS_LIST:
      if (argc == 1 && strcmp(argv[0], "--values") == 0)
        return cli_run_settings_list(client, format);
      cli_print_settings_list(format);
      return CLI_EXIT_OK;
    case CLI_COMMAND_SETTINGS_GET: {
      char operation[] = "get";
      char *settings_argv[] = {operation, argv[0]};
      return cli_run_settings(client, 2, settings_argv, format);
    }
    case CLI_COMMAND_SETTINGS_SET: {
      char operation[] = "set";
      char *settings_argv[] = {operation, argv[0], argv[1]};
      return cli_run_settings(client, 3, settings_argv, format);
    }
    case CLI_COMMAND_WALLPAPER_GET: {
      char operation[] = "get";
      char *wallpaper_argv[] = {operation, argv[0]};
      return cli_run_wallpaper(client, 2, wallpaper_argv, format);
    }
    case CLI_COMMAND_WALLPAPER_SET: {
      char operation[] = "set";
      char *wallpaper_argv[] = {operation, argv[0], argv[1]};
      return cli_run_wallpaper(client, 3, wallpaper_argv, format);
    }
    case CLI_COMMAND_WALLPAPER_CLEAR: {
      char operation[] = "clear";
      char *wallpaper_argv[] = {operation, argv[0]};
      return cli_run_wallpaper(client, 2, wallpaper_argv, format);
    }
    case CLI_COMMAND_WALLPAPER_STATE:
      return cli_run_wallpaper_state(client, argc, argv, format);
    case CLI_COMMAND_WALLPAPER_COLOR:
      return cli_run_wallpaper_color(client, argc, argv, format);
    case CLI_COMMAND_WALLPAPER_REACTIVE:
      return cli_run_wallpaper_reactive(client, argc, argv, format);
    case CLI_COMMAND_VISUALIZER_GET:
      return cli_run_visualizer_get(client, format);
    case CLI_COMMAND_VISUALIZER_SET:
      return cli_run_visualizer_set(client, argc, argv, format);
    case CLI_COMMAND_VISUALIZER_SOURCES:
      return cli_run_visualizer_sources(format);
    case CLI_COMMAND_WIDGETS_EDIT:
      return cli_run_widget_switch(argv[0], true, format);
    case CLI_COMMAND_WIDGETS_ON:
      return cli_run_widget_switch("on", false, format);
    case CLI_COMMAND_WIDGETS_OFF:
      return cli_run_widget_switch("off", false, format);
    case CLI_COMMAND_WIDGETS_STATUS:
      return cli_run_widget_switch("status", false, format);
    case CLI_COMMAND_STORAGE_LIST:
    case CLI_COMMAND_STORAGE_MOUNT:
    case CLI_COMMAND_STORAGE_UNMOUNT:
      return cli_run_storage(command->action, argc, argv, format);
    case CLI_COMMAND_NETWORK_LIST:
    case CLI_COMMAND_NETWORK_CONNECT_SFTP:
    case CLI_COMMAND_NETWORK_DISCONNECT:
      return cli_run_network(command->action, argc, argv, format);
    case CLI_COMMAND_AUTH_GITHUB_REPOS:
    case CLI_COMMAND_AUTH_GITHUB_SIGN_IN:
    case CLI_COMMAND_AUTH_GITHUB_REMOVE:
    case CLI_COMMAND_AUTH_GITHUB_STATUS:
#if defined(PLAINROOT_CLI_AUTH_ENABLED)
      if (command->action == CLI_COMMAND_AUTH_GITHUB_SIGN_IN)
        return cli_run_auth_github_sign_in(argv[0], argv[1], format);
      {
        const char *profile = NULL;
        bool oauth = false;
        for (int index = 0; index < argc; index++) {
          if (strcmp(argv[index], "--oauth") == 0) oauth = true;
          else if (strcmp(argv[index], "--yes") != 0) profile = argv[index];
        }
        if (profile == NULL) return CLI_EXIT_USAGE;
        if (command->action == CLI_COMMAND_AUTH_GITHUB_REMOVE)
          return cli_run_auth_github_remove(profile, oauth, format);
        if (command->action == CLI_COMMAND_AUTH_GITHUB_STATUS)
          return cli_run_auth_github_status(profile, oauth, format);
        return cli_run_auth_github_repos(profile, oauth, format);
      }
#else
      return CLI_EXIT_USAGE;
#endif
    case CLI_COMMAND_NOTIFY_SEND:
    case CLI_COMMAND_NOTIFY_CLOSE:
      return cli_run_notifications(command->action, argc, argv, format);
    case CLI_COMMAND_APPEARANCE_PREVIEW:
    case CLI_COMMAND_APPEARANCE_APPLY:
    case CLI_COMMAND_APPEARANCE_WALLPAPERS:
#if defined(PLAINROOT_CLI_APPEARANCE_ENABLED)
      if (command->action == CLI_COMMAND_APPEARANCE_WALLPAPERS)
        return cli_run_appearance_wallpapers(argc, argv, format);
      return cli_run_appearance(client, command->action, argc, argv, format);
#else
      return cli_print_error(
          format, CLI_EXIT_OPERATION_FAILED, "capability_unavailable",
          CLI_TR("Appearance commands are not available in this build."));
#endif
  }
  return CLI_EXIT_OPERATION_FAILED;
}
