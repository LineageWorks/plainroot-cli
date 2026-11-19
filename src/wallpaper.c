#include "cli.h"

#include <glib.h>
#include <errno.h>
#include <math.h>
#include <string.h>

static plainroot_settings_result_v1 read_wallpaper_state(
    plainroot_settings_client *client, const char *output_name,
    plainroot_settings_wallpaper_state_v1 *state, char *image_path,
    size_t image_path_size, char *solid_color, size_t solid_color_size) {
  char error[512] = {0};
  state->struct_size = sizeof(*state);
  return plainroot_settings_client_get_wallpaper_state_v1(
      client, output_name, state, image_path, image_path_size, solid_color,
      solid_color_size, error, sizeof(error));
}

static plainroot_settings_result_v1 write_wallpaper_state(
    plainroot_settings_client *client, const char *output_name,
    plainroot_settings_wallpaper_state_v1 *state, const char *image_path,
    const char *solid_color) {
  char error[512] = {0};
  uint64_t new_revision = state->revision;
  const plainroot_settings_result_v1 result =
      plainroot_settings_client_apply_wallpaper_state_v1(
          client, output_name, state, image_path, solid_color, &new_revision,
          error, sizeof(error));
  if (result == PLAINROOT_SETTINGS_RESULT_OK) state->revision = new_revision;
  return result;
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
    plainroot_settings_wallpaper_state_v1 state = {0};
    char solid_color[16] = {0};
    result = read_wallpaper_state(client, argv[1], &state, path, sizeof(path),
                                  solid_color, sizeof(solid_color));
    if (result == PLAINROOT_SETTINGS_RESULT_OK) {
      state.assignment_kind = new_path[0] == '\0'
          ? PLAINROOT_SETTINGS_WALLPAPER_NONE
          : PLAINROOT_SETTINGS_WALLPAPER_IMAGE;
      result = write_wallpaper_state(client, argv[1], &state, new_path, "");
    }
    if (result == PLAINROOT_SETTINGS_RESULT_OK)
      result_path = new_path;
  }

  int exit_code = cli_report_settings_result(format, result);
  if (exit_code != CLI_EXIT_OK) return exit_code;
  cli_print_wallpaper(format, argv[1], result_path, updated);
  return CLI_EXIT_OK;
}

int cli_run_wallpaper_state(plainroot_settings_client *client, int argc,
                            char *const argv[], cli_output_format format) {
  (void)argc;
  plainroot_settings_wallpaper_state_v1 state = {0};
  char image_path[4096] = {0};
  char solid_color[16] = {0};
  const plainroot_settings_result_v1 result = read_wallpaper_state(
      client, argv[0], &state, image_path, sizeof(image_path), solid_color,
      sizeof(solid_color));
  const int exit_code = cli_report_settings_result(format, result);
  if (exit_code != CLI_EXIT_OK) return exit_code;
  cli_print_wallpaper_state(format, argv[0], &state, image_path, solid_color,
                            false);
  return CLI_EXIT_OK;
}

int cli_run_wallpaper_color(plainroot_settings_client *client, int argc,
                            char *const argv[], cli_output_format format) {
  (void)argc;
  plainroot_settings_wallpaper_state_v1 state = {0};
  char image_path[4096] = {0};
  char solid_color[16] = {0};
  plainroot_settings_result_v1 result = read_wallpaper_state(
      client, argv[0], &state, image_path, sizeof(image_path), solid_color,
      sizeof(solid_color));
  if (result == PLAINROOT_SETTINGS_RESULT_OK) {
    state.assignment_kind = PLAINROOT_SETTINGS_WALLPAPER_SOLID;
    result = write_wallpaper_state(client, argv[0], &state, "", argv[1]);
  }
  const int exit_code = cli_report_settings_result(format, result);
  if (exit_code != CLI_EXIT_OK) return exit_code;
  g_strlcpy(solid_color, argv[1], sizeof(solid_color));
  image_path[0] = '\0';
  cli_print_wallpaper_state(format, argv[0], &state, image_path, solid_color,
                            true);
  return CLI_EXIT_OK;
}

int cli_run_wallpaper_reactive(plainroot_settings_client *client, int argc,
                               char *const argv[], cli_output_format format) {
  plainroot_settings_wallpaper_state_v1 state = {0};
  char image_path[4096] = {0};
  char solid_color[16] = {0};
  plainroot_settings_result_v1 result = read_wallpaper_state(
      client, argv[0], &state, image_path, sizeof(image_path), solid_color,
      sizeof(solid_color));
  if (result == PLAINROOT_SETTINGS_RESULT_OK) {
    state.audio_reactive_enabled = strcmp(argv[1], "on") == 0 ? 1 : 0;
    if (argc > 2) {
      char *end = NULL;
      errno = 0;
      const double gain = g_ascii_strtod(argv[2], &end);
      if (errno != 0 || end == argv[2] || *end != '\0' ||
          !isfinite(gain) || gain < 0.0 || gain > 10.0)
        return cli_print_error(
            format, CLI_EXIT_USAGE, "invalid_argument",
            CLI_TR("Gain must be a number from 0 to 10."));
      state.audio_gain = gain;
    }
    result = write_wallpaper_state(client, argv[0], &state, image_path,
                                   solid_color);
  }
  const int exit_code = cli_report_settings_result(format, result);
  if (exit_code != CLI_EXIT_OK) return exit_code;
  cli_print_wallpaper_state(format, argv[0], &state, image_path, solid_color,
                            true);
  return CLI_EXIT_OK;
}
