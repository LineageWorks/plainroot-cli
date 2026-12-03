#ifndef PLAINROOT_CLI_COMMANDS_H
#define PLAINROOT_CLI_COMMANDS_H

#include "cli.h"

typedef enum {
  CLI_COMMAND_LIST,
  CLI_COMMAND_DESCRIBE,
  CLI_COMMAND_HELP,
  CLI_COMMAND_VERSION,
  CLI_COMMAND_SETTINGS_LIST,
  CLI_COMMAND_SETTINGS_GET,
  CLI_COMMAND_SETTINGS_SET,
  CLI_COMMAND_WALLPAPER_GET,
  CLI_COMMAND_WALLPAPER_SET,
  CLI_COMMAND_WALLPAPER_CLEAR,
  CLI_COMMAND_WALLPAPER_STATE,
  CLI_COMMAND_WALLPAPER_COLOR,
  CLI_COMMAND_WALLPAPER_REACTIVE,
  CLI_COMMAND_VISUALIZER_GET,
  CLI_COMMAND_VISUALIZER_SET,
  CLI_COMMAND_VISUALIZER_SOURCES,
  CLI_COMMAND_WIDGETS_EDIT,
  CLI_COMMAND_WIDGETS_ON,
  CLI_COMMAND_WIDGETS_OFF,
  CLI_COMMAND_WIDGETS_STATUS,
  CLI_COMMAND_STORAGE_LIST,
  CLI_COMMAND_STORAGE_MOUNT,
  CLI_COMMAND_STORAGE_UNMOUNT,
  CLI_COMMAND_NETWORK_LIST,
  CLI_COMMAND_NETWORK_CONNECT_SFTP,
  CLI_COMMAND_NETWORK_DISCONNECT,
  CLI_COMMAND_AUTH_GITHUB_REPOS,
  CLI_COMMAND_AUTH_GITHUB_SIGN_IN,
  CLI_COMMAND_AUTH_GITHUB_REMOVE,
  CLI_COMMAND_AUTH_GITHUB_STATUS,
  CLI_COMMAND_NOTIFY_SEND,
  CLI_COMMAND_NOTIFY_CLOSE,
  CLI_COMMAND_APPEARANCE_PREVIEW,
  CLI_COMMAND_APPEARANCE_APPLY,
  CLI_COMMAND_APPEARANCE_WALLPAPERS,
} cli_command_action;

typedef struct {
  const char *name;
  const char *type;
  const char *description;
  const char *const *choices;
  size_t choice_count;
  bool required;
} cli_argument_metadata;

typedef struct {
  const char *name;
  const char *description;
  const char *value_name;
  const char *value_type;
  const char *const *choices;
  size_t choice_count;
  bool required;
} cli_option_metadata;

typedef struct {
  const char *path;
  const char *usage;
  const char *summary;
  const char *description;
  const cli_argument_metadata *arguments;
  size_t argument_count;
  const cli_option_metadata *options;
  size_t option_count;
  cli_command_action action;
} cli_command;

size_t cli_command_count(void);
const cli_command *cli_command_at(size_t index);
const cli_command *cli_command_match(int argc, char *const argv[],
                                     size_t *matched_words);
bool cli_command_path_matches_query(const cli_command *command, int argc,
                                    char *const argv[]);
bool cli_command_query_valid(int argc, char *const argv[]);
bool cli_command_arguments_valid(const cli_command *command, int argc,
                                 char *const argv[]);
bool cli_command_needs_service(const cli_command *command, int argc,
                               char *const argv[]);
int cli_execute_command(plainroot_settings_client *client,
                        const cli_command *command, int argc,
                        char *const argv[], cli_output_format format);
int cli_run_storage(cli_command_action action, int argc, char *const argv[],
                    cli_output_format format);
int cli_run_network(cli_command_action action, int argc, char *const argv[],
                    cli_output_format format);
int cli_run_notifications(cli_command_action action, int argc, char *const argv[],
                          cli_output_format format);
int cli_run_widget_switch(const char *state, bool editing, cli_output_format format);
#if defined(PLAINROOT_CLI_AUTH_ENABLED)
int cli_run_auth_github_repos(const char *profile, bool oauth, cli_output_format format);
int cli_run_auth_github_status(const char *profile, bool oauth, cli_output_format format);
int cli_run_auth_github_remove(const char *profile, bool oauth, cli_output_format format);
int cli_run_auth_github_sign_in(const char *profile, const char *client_id,
                               cli_output_format format);
#endif
#if defined(PLAINROOT_CLI_APPEARANCE_ENABLED)
int cli_run_appearance(plainroot_settings_client *client,
                       cli_command_action action, int argc,
                       char *const argv[], cli_output_format format);
#endif

#endif
