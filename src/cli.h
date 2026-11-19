#ifndef PLAINROOT_CLI_H
#define PLAINROOT_CLI_H

#include <stdbool.h>
#include <stddef.h>

#include <plainroot/settings/client.h>
#include <plainroot/i18n/i18n.h>
#include <plainroot/audio/audio.h>
#if defined(PLAINROOT_CLI_APPEARANCE_ENABLED)
#include <plainroot/appearance/operations.h>
#endif

#define CLI_N(message) message
#define CLI_TR(message) plainroot_i18n_gettext_v1("plainroot-cli", message)

typedef enum {
  CLI_OUTPUT_TEXT,
  CLI_OUTPUT_JSON,
} cli_output_format;

enum {
  CLI_EXIT_OK = 0,
  CLI_EXIT_USAGE = 2,
  CLI_EXIT_SERVICE_UNAVAILABLE = 3,
  CLI_EXIT_OPERATION_FAILED = 4,
};

void cli_print_command_list(cli_output_format format);
void cli_print_command_description(cli_output_format format, int argc,
                                   char *const argv[]);
void cli_print_command_help(cli_output_format format, int argc,
                            char *const argv[]);
void cli_print_version(cli_output_format format);
void cli_print_settings_list(cli_output_format format);
void cli_print_setting_keys(cli_output_format format,
                            const char *const *keys, size_t count);
void cli_print_settings_values(cli_output_format format,
                               const char *const *keys,
                               const char *const *values, size_t count);
int cli_run_settings(plainroot_settings_client *client, int argc, char **argv,
                     cli_output_format format);
int cli_run_settings_list(plainroot_settings_client *client,
                          cli_output_format format);
int cli_run_wallpaper(plainroot_settings_client *client, int argc, char **argv,
                      cli_output_format format);
int cli_run_wallpaper_state(plainroot_settings_client *client, int argc,
                            char *const argv[], cli_output_format format);
int cli_run_wallpaper_color(plainroot_settings_client *client, int argc,
                            char *const argv[], cli_output_format format);
int cli_run_wallpaper_reactive(plainroot_settings_client *client, int argc,
                               char *const argv[], cli_output_format format);
int cli_run_visualizer_get(plainroot_settings_client *client,
                           cli_output_format format);
int cli_run_visualizer_set(plainroot_settings_client *client, int argc,
                           char *const argv[], cli_output_format format);
int cli_run_visualizer_sources(cli_output_format format);

void cli_print_setting(cli_output_format format, const char *key,
                       const char *value, bool updated);
void cli_print_wallpaper(cli_output_format format, const char *output_name,
                         const char *path, bool updated);
void cli_print_wallpaper_state(
    cli_output_format format, const char *output_name,
    const plainroot_settings_wallpaper_state_v1 *state,
    const char *image_path, const char *solid_color, bool updated);
void cli_print_visualizer_state(
    cli_output_format format,
    const plainroot_settings_visualizer_state_v1 *state,
    const char *output_name, const char *source_node_name,
    const char *accent_color, bool updated);
int cli_print_error(cli_output_format format, int exit_code, const char *code,
                    const char *message);
int cli_report_settings_result(cli_output_format format,
                               plainroot_settings_result_v1 result);
#if defined(PLAINROOT_CLI_APPEARANCE_ENABLED)
void cli_print_appearance_preview(
    cli_output_format format,
    const plainroot_appearance_selection_v1 *selection,
    const plainroot_appearance_theme_snapshot_v1 *theme,
    const char *theme_id);
void cli_print_appearance_apply_result(
    cli_output_format format, bool succeeded,
    const plainroot_appearance_selection_v1 *selection,
    const char *theme_id, const char *output_name,
    const plainroot_appearance_apply_report_v1 *report,
    const char *error_code, const char *message, const char *detail);
void cli_print_appearance_wallpapers(
    cli_output_format format, uint32_t requested_location,
    const plainroot_appearance_wallpaper_v1 *wallpapers, size_t count);
int cli_run_appearance_wallpapers(int argc, char *const argv[],
                                  cli_output_format format);
#endif

#endif
