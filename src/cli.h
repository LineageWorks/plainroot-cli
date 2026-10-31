#ifndef PLAINROOT_CLI_H
#define PLAINROOT_CLI_H

#include <stdbool.h>
#include <stddef.h>

#include <plainroot/settings/client.h>
#include <plainroot/i18n/i18n.h>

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

void cli_print_setting(cli_output_format format, const char *key,
                       const char *value, bool updated);
void cli_print_wallpaper(cli_output_format format, const char *output_name,
                         const char *path, bool updated);
int cli_print_error(cli_output_format format, int exit_code, const char *code,
                    const char *message);
int cli_report_settings_result(cli_output_format format,
                               plainroot_settings_result_v1 result);

#endif
