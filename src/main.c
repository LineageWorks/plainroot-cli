#include "cli.h"

#include <glib.h>
#include <stdio.h>
#include <string.h>

#ifndef PLAINROOT_CLI_VERSION
#define PLAINROOT_CLI_VERSION "unknown"
#endif

static void print_usage(void) {
  puts("Usage: plainroot-ctl [--json] COMMAND\n"
       "\n"
       "Commands:\n"
       "  list                              List all commands\n"
       "  settings list [--values]          List supported settings\n"
       "  settings get KEY                 Read a supported setting\n"
       "  settings set KEY VALUE           Update a supported setting\n"
       "  wallpaper get OUTPUT             Read an output wallpaper\n"
       "  wallpaper set OUTPUT ABS_PATH   Set an output wallpaper\n"
       "  wallpaper clear OUTPUT          Clear an output wallpaper\n"
       "\n"
       "Setting keys: active-theme, color-scheme, default-output\n"
       "Use --json for schema_version 1 JSON output.");
}

static bool command_arguments_are_valid_utf8(int argc, char **argv) {
  for (int index = 0; index < argc; index++)
    if (!g_utf8_validate(argv[index], -1, NULL)) return false;
  return true;
}

static int print_version(cli_output_format format) {
  if (format == CLI_OUTPUT_JSON)
    printf("{\"schema_version\":1,\"version\":\"%s\"}\n",
           PLAINROOT_CLI_VERSION);
  else
    printf("plainroot-ctl %s\n", PLAINROOT_CLI_VERSION);
  return CLI_EXIT_OK;
}

static int client_creation_exit_code(plainroot_settings_result_v1 result) {
  if (result == PLAINROOT_SETTINGS_RESULT_SERVICE_UNAVAILABLE)
    return CLI_EXIT_SERVICE_UNAVAILABLE;
  if (result == PLAINROOT_SETTINGS_RESULT_INVALID_ARGUMENT)
    return CLI_EXIT_USAGE;
  return CLI_EXIT_OPERATION_FAILED;
}

static const char *client_creation_error_code(
    plainroot_settings_result_v1 result) {
  if (result == PLAINROOT_SETTINGS_RESULT_SERVICE_UNAVAILABLE)
    return "service_unavailable";
  if (result == PLAINROOT_SETTINGS_RESULT_TIMEOUT) return "timeout";
  if (result == PLAINROOT_SETTINGS_RESULT_INVALID_ARGUMENT)
    return "invalid_argument";
  if (result == PLAINROOT_SETTINGS_RESULT_PERMISSION_DENIED)
    return "permission_denied";
  if (result == PLAINROOT_SETTINGS_RESULT_STORAGE_FAILURE)
    return "storage_failure";
  return "operation_failed";
}

int main(int argc, char **argv) {
  int command_index = 1;
  cli_output_format format = CLI_OUTPUT_TEXT;
  plainroot_settings_client *client;
  plainroot_settings_result_v1 settings_result;
  char error[512] = {0};
  int result;

  if (command_index < argc && strcmp(argv[command_index], "--json") == 0) {
    format = CLI_OUTPUT_JSON;
    command_index++;
  }

  if (command_index >= argc || strcmp(argv[command_index], "--help") == 0 ||
      strcmp(argv[command_index], "help") == 0) {
    print_usage();
    return command_index >= argc ? CLI_EXIT_USAGE : CLI_EXIT_OK;
  }
  if (strcmp(argv[command_index], "--version") == 0) {
    if (command_index + 1 != argc)
      return cli_print_error(format, CLI_EXIT_USAGE, "usage",
                             "--version does not accept arguments");
    return print_version(format);
  }

  if (strcmp(argv[command_index], "list") == 0) {
    if (command_index + 1 != argc)
      return cli_print_error(format, CLI_EXIT_USAGE, "usage",
                             "list does not accept arguments");
    cli_print_command_list(format);
    return CLI_EXIT_OK;
  }

  char **command_args = argv + command_index + 1;
  int command_argc = argc - command_index - 1;
  if (!command_arguments_are_valid_utf8(command_argc, command_args))
    return cli_print_error(format, CLI_EXIT_USAGE, "invalid_utf8",
                           "command arguments must be valid UTF-8");
  bool settings = strcmp(argv[command_index], "settings") == 0;
  bool wallpaper = strcmp(argv[command_index], "wallpaper") == 0;
  if (!settings && !wallpaper)
    return cli_print_error(format, CLI_EXIT_USAGE, "usage",
                           "unknown command; use --help for usage");
  if (settings && !cli_settings_arguments_valid(command_argc, command_args))
    return cli_print_error(format, CLI_EXIT_USAGE, "usage",
                           "invalid settings command; use --help for usage");
  if (wallpaper && !cli_wallpaper_arguments_valid(command_argc, command_args))
    return cli_print_error(format, CLI_EXIT_USAGE, "usage",
                           "invalid wallpaper command; use --help for usage");

  if (settings && command_argc == 1 &&
      strcmp(command_args[0], "list") == 0) {
    cli_print_settings_list(format);
    return CLI_EXIT_OK;
  }

  client = plainroot_settings_client_create_with_result_v1(
      error, sizeof(error), &settings_result);
  if (client == NULL) {
    result = cli_print_error(
        format, client_creation_exit_code(settings_result),
        client_creation_error_code(settings_result),
        error[0] == '\0' ? "could not connect to the session settings service"
                         : error);
    return result;
  }

  if (settings && strcmp(command_args[0], "list") == 0)
    result = cli_run_settings_list(client, format);
  else if (settings)
    result = cli_run_settings(client, command_argc, command_args, format);
  else
    result = cli_run_wallpaper(client, command_argc, command_args, format);

  plainroot_settings_client_destroy(client);
  return result;
}
