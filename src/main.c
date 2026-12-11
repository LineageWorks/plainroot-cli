#include "cli.h"
#include "commands.h"

#include <glib.h>
#include <plainroot/i18n/i18n.h>

#include <string.h>

typedef struct {
  int count;
  char **values;
} parsed_arguments;

static bool command_arguments_are_valid_utf8(int argc, char *const argv[]) {
  for (int index = 0; index < argc; index++)
    if (!g_utf8_validate(argv[index], -1, NULL)) return false;
  return true;
}

static int initialize_localization(cli_output_format format) {
  plainroot_i18n_options_v1 options = {0};
  options.struct_size = sizeof(options);
  char error[512] = {0};
  plainroot_i18n_result_v1 result =
      plainroot_i18n_initialize_v1(&options, error, sizeof(error));
  if (result != PLAINROOT_I18N_RESULT_OK)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                           "localization_failure",
                           CLI_TR("Could not initialize localization."));
  result = plainroot_i18n_bind_domain_v1("plainroot-cli", NULL, error,
                                         sizeof(error));
  if (result != PLAINROOT_I18N_RESULT_OK)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                           "localization_failure",
                           CLI_TR("Could not load translations."));
  return CLI_EXIT_OK;
}

static void parse_arguments(int argc, char **argv, parsed_arguments *parsed,
                            cli_output_format *format, bool *help_requested) {
  parsed->count = 0;
  parsed->values = g_new0(char *, (size_t)argc + 1);
  *format = CLI_OUTPUT_TEXT;
  *help_requested = false;
  for (int index = 1; index < argc; index++) {
    if (strcmp(argv[index], "--json") == 0) {
      *format = CLI_OUTPUT_JSON;
    } else if (strcmp(argv[index], "--help") == 0 ||
               strcmp(argv[index], "-h") == 0) {
      *help_requested = true;
    } else {
      parsed->values[parsed->count++] = argv[index];
    }
  }
}

static int print_invalid_command(cli_output_format format) {
  return cli_print_error(format, CLI_EXIT_USAGE, "usage",
                         CLI_TR("Unknown or incomplete command. Use --help for usage."));
}

static int run_command(cli_output_format format, int argc, char **argv) {
  size_t matched_words = 0;
  const cli_command *command = cli_command_match(argc, argv, &matched_words);
  if (command == NULL) return print_invalid_command(format);

  char *const *arguments = argv + matched_words;
  const int argument_count = argc - (int)matched_words;
  if (!cli_command_arguments_valid(command, argument_count,
                                   (char *const *)arguments))
    return cli_print_error(format, CLI_EXIT_USAGE, "invalid_argument",
                           CLI_TR("Invalid arguments. Use --help for command usage."));

  if (!cli_command_needs_service(command, argument_count,
                                 (char *const *)arguments))
    return cli_execute_command(NULL, command, argument_count,
                               (char *const *)arguments, format);

  char error[512] = {0};
  plainroot_settings_result_v1 service_result =
      PLAINROOT_SETTINGS_RESULT_OK;
  plainroot_settings_client *client =
      plainroot_settings_client_create_with_result_v1(
          error, sizeof(error), &service_result);
  if (client == NULL)
    return cli_report_settings_result(format, service_result);

  int result = cli_execute_command(client, command, argument_count,
                                   (char *const *)arguments, format);
  plainroot_settings_client_destroy(client);
  return result;
}

int main(int argc, char **argv) {
  /* Ignore a relative XDG config base before GLib caches the directory. */
  const char *config = g_getenv("XDG_CONFIG_HOME");
  if (config && *config && !g_path_is_absolute(config))
    g_unsetenv("XDG_CONFIG_HOME");

  parsed_arguments parsed;
  cli_output_format format;
  bool help_requested;
  parse_arguments(argc, argv, &parsed, &format, &help_requested);

  int localization_result = initialize_localization(format);
  if (localization_result != CLI_EXIT_OK) {
    g_free(parsed.values);
    return localization_result;
  }

  if (!command_arguments_are_valid_utf8(parsed.count, parsed.values)) {
    int result = cli_print_error(format, CLI_EXIT_USAGE, "invalid_utf8",
                                 CLI_TR("Command arguments must be valid UTF-8."));
    g_free(parsed.values);
    return result;
  }

  if (help_requested) {
    int result;
    if (parsed.count > 0 && strcmp(parsed.values[0], "help") == 0) {
      char **query = parsed.values + 1;
      int query_count = parsed.count - 1;
      if (!cli_command_query_valid(query_count, query))
        result = print_invalid_command(format);
      else {
        cli_print_command_help(format, query_count, query);
        result = CLI_EXIT_OK;
      }
    } else if (parsed.count == 0) {
      cli_print_command_help(format, 0, NULL);
      result = CLI_EXIT_OK;
    } else {
      size_t matched_words = 0;
      const cli_command *match =
          cli_command_match(parsed.count, parsed.values, &matched_words);
      int query_count = match == NULL ? 1 : (int)matched_words;
      if (query_count > parsed.count) query_count = parsed.count;
      if (!cli_command_query_valid(query_count, parsed.values))
        result = print_invalid_command(format);
      else {
        cli_print_command_help(format, query_count, parsed.values);
        result = CLI_EXIT_OK;
      }
    }
    g_free(parsed.values);
    return result;
  }

  if (parsed.count == 0) {
    cli_print_command_help(format, 0, NULL);
    g_free(parsed.values);
    return CLI_EXIT_USAGE;
  }

  const cli_command *command = cli_command_match(parsed.count, parsed.values,
                                                 NULL);
  if (command == NULL) {
    int result = print_invalid_command(format);
    g_free(parsed.values);
    return result;
  }

  size_t matched_words = 0;
  command = cli_command_match(parsed.count, parsed.values, &matched_words);
  char **arguments = parsed.values + matched_words;
  int argument_count = parsed.count - (int)matched_words;
  if ((command->action == CLI_COMMAND_HELP ||
       command->action == CLI_COMMAND_DESCRIBE) &&
      !cli_command_query_valid(argument_count, arguments)) {
    int result = cli_print_error(
        format, CLI_EXIT_USAGE, "invalid_argument",
        CLI_TR("Unknown command path. Use describe to list command metadata."));
    g_free(parsed.values);
    return result;
  }

  int result = run_command(format, parsed.count, parsed.values);
  g_free(parsed.values);
  return result;
}
