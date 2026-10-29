#include "cli.h"

#include <string.h>

bool cli_wallpaper_arguments_valid(int argc, char **argv) {
  if (argc == 2 && (strcmp(argv[0], "get") == 0 ||
                    strcmp(argv[0], "clear") == 0))
    return argv[1][0] != '\0';
  if (argc == 3 && strcmp(argv[0], "set") == 0)
    return argv[1][0] != '\0' && argv[2][0] == '/';
  return false;
}

static int report_result(cli_output_format format,
                         plainroot_settings_result_v1 result,
                         const char *error) {
  if (result == PLAINROOT_SETTINGS_RESULT_OK) return CLI_EXIT_OK;
  if (result == PLAINROOT_SETTINGS_RESULT_INVALID_ARGUMENT)
    return cli_print_error(format, CLI_EXIT_USAGE, "invalid_argument",
                           error[0] == '\0' ? "invalid wallpaper arguments"
                                             : error);
  if (result == PLAINROOT_SETTINGS_RESULT_BUFFER_TOO_SMALL)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                           "value_too_large", error);
  if (result == PLAINROOT_SETTINGS_RESULT_SERVICE_UNAVAILABLE)
    return cli_print_error(
        format, CLI_EXIT_SERVICE_UNAVAILABLE, "service_unavailable",
        error[0] == '\0' ? "settings service is unavailable" : error);
  if (result == PLAINROOT_SETTINGS_RESULT_TIMEOUT)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "timeout",
                           error[0] == '\0' ? "wallpaper request timed out"
                                             : error);
  if (result == PLAINROOT_SETTINGS_RESULT_PERMISSION_DENIED)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                           "permission_denied",
                           error[0] == '\0' ? "wallpaper change was denied"
                                             : error);
  if (result == PLAINROOT_SETTINGS_RESULT_STORAGE_FAILURE)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                           "storage_failure",
                           error[0] == '\0' ? "wallpaper storage failed"
                                             : error);
  return cli_print_error(
      format, CLI_EXIT_OPERATION_FAILED, "operation_failed",
      error[0] == '\0' ? "wallpaper operation failed" : error);
}

int cli_run_wallpaper(plainroot_settings_client *client, int argc, char **argv,
                      cli_output_format format) {
  (void)argc;
  char path[4096] = {0};
  const char *result_path = path;
  char error[512] = {0};
  bool updated = strcmp(argv[0], "set") == 0 ||
                 strcmp(argv[0], "clear") == 0;
  plainroot_settings_result_v1 result;

  if (strcmp(argv[0], "get") == 0) {
    result = plainroot_settings_client_get_wallpaper_for_output_v1(
        client, argv[1], path, sizeof(path), error, sizeof(error));
  } else {
    const char *new_path = strcmp(argv[0], "clear") == 0 ? "" : argv[2];
    result = plainroot_settings_client_set_wallpaper_for_output_v1(
        client, argv[1], new_path, error, sizeof(error));
    if (result == PLAINROOT_SETTINGS_RESULT_OK)
      result_path = new_path;
  }

  int exit_code = report_result(format, result, error);
  if (exit_code != CLI_EXIT_OK) return exit_code;
  cli_print_wallpaper(format, argv[1], result_path, updated);
  return CLI_EXIT_OK;
}
