#include "cli.h"

#include <string.h>

static const char *setting_keys[] = {
    "active-theme", "color-scheme", "default-output",
};

static bool is_setting_key(const char *key) {
  return strcmp(key, "active-theme") == 0 ||
         strcmp(key, "color-scheme") == 0 ||
         strcmp(key, "default-output") == 0;
}

bool cli_settings_arguments_valid(int argc, char **argv) {
  if (argc == 1 && strcmp(argv[0], "list") == 0) return true;
  if (argc == 2 && strcmp(argv[0], "list") == 0 &&
      strcmp(argv[1], "--values") == 0)
    return true;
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
  if (result == PLAINROOT_SETTINGS_RESULT_SERVICE_UNAVAILABLE)
    return cli_print_error(
        format, CLI_EXIT_SERVICE_UNAVAILABLE, "service_unavailable",
        error[0] == '\0' ? "settings service is unavailable" : error);
  if (result == PLAINROOT_SETTINGS_RESULT_TIMEOUT)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "timeout",
                           error[0] == '\0' ? "settings request timed out"
                                             : error);
  if (result == PLAINROOT_SETTINGS_RESULT_PERMISSION_DENIED)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                           "permission_denied",
                           error[0] == '\0' ? "settings change was denied"
                                             : error);
  if (result == PLAINROOT_SETTINGS_RESULT_STORAGE_FAILURE)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                           "storage_failure",
                           error[0] == '\0' ? "settings storage failed"
                                             : error);
  return cli_print_error(
      format, CLI_EXIT_OPERATION_FAILED, "operation_failed",
      error[0] == '\0' ? "settings operation failed" : error);
}

void cli_print_settings_list(cli_output_format format) {
  cli_print_setting_keys(format, setting_keys,
                         sizeof(setting_keys) / sizeof(setting_keys[0]));
}

int cli_run_settings_list(plainroot_settings_client *client,
                          cli_output_format format) {
  char values[sizeof(setting_keys) / sizeof(setting_keys[0])][4096] = {{0}};
  char error[512] = {0};
  plainroot_settings_result_v1 result =
      plainroot_settings_client_get_selection_snapshot_v1(
          client,
          values[0], sizeof(values[0]),
          values[1], sizeof(values[1]),
          values[2], sizeof(values[2]),
          error, sizeof(error));
  int exit_code = report_result(format, result, error);
  if (exit_code != CLI_EXIT_OK) return exit_code;

  const char *value_pointers[sizeof(setting_keys) / sizeof(setting_keys[0])];
  for (size_t index = 0;
       index < sizeof(setting_keys) / sizeof(setting_keys[0]); index++)
    value_pointers[index] = values[index];
  cli_print_settings_values(format, setting_keys, value_pointers,
                            sizeof(setting_keys) / sizeof(setting_keys[0]));
  return CLI_EXIT_OK;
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
