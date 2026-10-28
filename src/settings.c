#include "cli.h"

#include <string.h>

static bool is_setting_key(const char *key) {
  return strcmp(key, "active-theme") == 0 ||
         strcmp(key, "color-scheme") == 0 ||
         strcmp(key, "default-output") == 0;
}

bool cli_settings_arguments_valid(int argc, char **argv) {
  if (argc == 1 && strcmp(argv[0], "list") == 0) return true;
  if (argc == 2 && strcmp(argv[0], "get") == 0)
    return is_setting_key(argv[1]);
  if (argc == 3 && strcmp(argv[0], "set") == 0)
    return is_setting_key(argv[1]);
  return false;
}

static plainroot_settings_result_v1 get_setting(
    plainroot_settings_client *client, const char *key, char *value,
    size_t value_size, char *error, size_t error_size) {
  if (strcmp(key, "active-theme") == 0)
    return plainroot_settings_client_get_active_theme_v1(
        client, value, value_size, error, error_size);
  if (strcmp(key, "color-scheme") == 0)
    return plainroot_settings_client_get_color_scheme_v1(
        client, value, value_size, error, error_size);
  return plainroot_settings_client_get_default_output_v1(
      client, value, value_size, error, error_size);
}

static plainroot_settings_result_v1 set_setting(
    plainroot_settings_client *client, const char *key, const char *value,
    char *error, size_t error_size) {
  if (strcmp(key, "active-theme") == 0)
    return plainroot_settings_client_set_active_theme_v1(
        client, value, error, error_size);
  if (strcmp(key, "color-scheme") == 0)
    return plainroot_settings_client_set_color_scheme_v1(
        client, value, error, error_size);
  return plainroot_settings_client_set_default_output_v1(
      client, value, error, error_size);
}

static int report_result(cli_output_format format,
                         plainroot_settings_result_v1 result,
                         const char *error) {
  if (result == PLAINROOT_SETTINGS_RESULT_OK) return CLI_EXIT_OK;
  if (result == PLAINROOT_SETTINGS_RESULT_INVALID_ARGUMENT)
    return cli_print_error(format, CLI_EXIT_USAGE, "invalid_argument",
                           error[0] == '\0' ? "invalid setting value" : error);
  if (result == PLAINROOT_SETTINGS_RESULT_BUFFER_TOO_SMALL)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                           "value_too_large", error);
  return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "operation_failed",
                         error[0] == '\0' ? "settings operation failed" : error);
}

int cli_run_settings(plainroot_settings_client *client, int argc, char **argv,
                     cli_output_format format) {
  (void)argc;
  char value[4096] = {0};
  char error[512] = {0};
  bool updated = strcmp(argv[0], "set") == 0;
  plainroot_settings_result_v1 result;

  if (updated)
    result = set_setting(client, argv[1], argv[2], error, sizeof(error));
  else
    result = get_setting(client, argv[1], value, sizeof(value), error,
                         sizeof(error));

  int exit_code = report_result(format, result, error);
  if (exit_code != CLI_EXIT_OK) return exit_code;
  cli_print_setting(format, argv[1], updated ? argv[2] : value, updated);
  return CLI_EXIT_OK;
}
