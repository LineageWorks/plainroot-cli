#include "cli.h"

#include <string.h>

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

  int exit_code = cli_report_settings_result(format, result);
  if (exit_code != CLI_EXIT_OK) return exit_code;
  cli_print_wallpaper(format, argv[1], result_path, updated);
  return CLI_EXIT_OK;
}
