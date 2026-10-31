#include "commands.h"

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
static const cli_option_metadata settings_list_options[] = {
    {"--values", CLI_N("Read the current values of the supported settings.")},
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
  while (*cursor == ' ') cursor++;
  return *cursor == '\0';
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

static bool argument_matches(const cli_argument_metadata *argument,
                             const char *value) {
  if (argument->type != NULL &&
      strcmp(argument->type, "absolute-path") == 0)
    return value[0] == '/';
  if (argument->type != NULL &&
      strcmp(argument->type, "output-name") == 0) {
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
  if (argument->choice_count > 0) {
    for (size_t index = 0; index < argument->choice_count; index++)
      if (strcmp(value, argument->choices[index]) == 0) return true;
    return false;
  }
  return true;
}

bool cli_command_arguments_valid(const cli_command *command, int argc,
                                 char *const argv[]) {
  if (command == NULL || argc < 0) return false;
  if (command->action == CLI_COMMAND_DESCRIBE ||
      command->action == CLI_COMMAND_HELP)
    return cli_command_query_valid(argc, argv);

  size_t positional_count = 0;
  for (int index = 0; index < argc; index++) {
    bool recognized_option = false;
    for (size_t option = 0; option < command->option_count; option++) {
      if (strcmp(argv[index], command->options[option].name) == 0) {
        for (int previous = 0; previous < index; previous++)
          if (strcmp(argv[previous], argv[index]) == 0) return false;
        recognized_option = true;
        break;
      }
    }
    if (!recognized_option) positional_count++;
  }
  size_t required_count = 0;
  for (size_t index = 0; index < command->argument_count; index++)
    if (command->arguments[index].required) required_count++;
  if (positional_count < required_count ||
      positional_count > command->argument_count)
    return false;
  size_t argument_index = 0;
  for (int index = 0; index < argc; index++) {
    bool recognized_option = false;
    for (size_t option = 0; option < command->option_count; option++)
      if (strcmp(argv[index], command->options[option].name) == 0) {
        recognized_option = true;
        break;
      }
    if (!recognized_option &&
        !argument_matches(&command->arguments[argument_index++], argv[index]))
      return false;
  }
  for (; argument_index < command->argument_count; argument_index++)
    if (command->arguments[argument_index].required) return false;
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
      return true;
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
  }
  return CLI_EXIT_OPERATION_FAILED;
}
