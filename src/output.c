#include "cli.h"
#include "commands.h"
#include "json_output.h"

#include <stdio.h>

#ifndef PLAINROOT_CLI_VERSION
#define PLAINROOT_CLI_VERSION "unknown"
#endif

static void write_command_metadata(FILE *stream, const cli_command *command) {
  fputs("{\"path\":", stream);
  cli_write_json_string(stream, command->path);
  fputs(",\"usage\":", stream);
  cli_write_json_string(stream, command->usage);
  fputs(",\"summary\":", stream);
  cli_write_json_string(stream, CLI_TR(command->summary));
  fputs(",\"description\":", stream);
  cli_write_json_string(stream, CLI_TR(command->description));
  fputs(",\"arguments\":[", stream);
  for (size_t index = 0; index < command->argument_count; index++) {
    const cli_argument_metadata *argument = &command->arguments[index];
    if (index != 0) fputc(',', stream);
    fputs("{\"name\":", stream);
    cli_write_json_string(stream, argument->name);
    fputs(",\"type\":", stream);
    cli_write_json_string(stream, argument->type);
    fprintf(stream, ",\"required\":%s,\"description\":",
            argument->required ? "true" : "false");
    cli_write_json_string(stream, CLI_TR(argument->description));
    fputs(",\"choices\":[", stream);
    for (size_t choice = 0; choice < argument->choice_count; choice++) {
      if (choice != 0) fputc(',', stream);
      cli_write_json_string(stream, argument->choices[choice]);
    }
    fputs("]}", stream);
  }
  fputs("],\"options\":[", stream);
  for (size_t index = 0; index < command->option_count; index++) {
    const cli_option_metadata *option = &command->options[index];
    if (index != 0) fputc(',', stream);
    fputs("{\"name\":", stream);
    cli_write_json_string(stream, option->name);
    fputs(",\"value_name\":", stream);
    if (option->value_name == NULL)
      fputs("null", stream);
    else
      cli_write_json_string(stream, option->value_name);
    fputs(",\"value_type\":", stream);
    if (option->value_type == NULL)
      fputs("null", stream);
    else
      cli_write_json_string(stream, option->value_type);
    fprintf(stream, ",\"required\":%s,\"choices\":[",
            option->required ? "true" : "false");
    for (size_t choice = 0; choice < option->choice_count; choice++) {
      if (choice != 0) fputc(',', stream);
      cli_write_json_string(stream, option->choices[choice]);
    }
    fputs("],\"description\":", stream);
    cli_write_json_string(stream, CLI_TR(option->description));
    fputc('}', stream);
  }
  fputs("]}", stream);
}

static bool command_is_selected(const cli_command *command, int argc,
                               char *const argv[]) {
  return cli_command_path_matches_query(command, argc, argv);
}

static void write_command_array(FILE *stream, int argc, char *const argv[]) {
  size_t written = 0;
  fputc('[', stream);
  for (size_t index = 0; index < cli_command_count(); index++) {
    const cli_command *command = cli_command_at(index);
    if (!command_is_selected(command, argc, argv)) continue;
    if (written++ != 0) fputc(',', stream);
    write_command_metadata(stream, command);
  }
  fputc(']', stream);
}

static void print_argument_text(const cli_argument_metadata *argument) {
  printf("  %s (%s, %s): %s\n", argument->name, argument->type,
         argument->required ? CLI_TR("required") : CLI_TR("optional"),
         CLI_TR(argument->description));
  if (argument->choice_count > 0) {
    printf("    %s: ", CLI_TR("Choices"));
    for (size_t index = 0; index < argument->choice_count; index++)
      printf("%s%s", index == 0 ? "" : ", ", argument->choices[index]);
    putchar('\n');
  }
}

static void print_command_text(const cli_command *command) {
  printf("%s: %s\n", CLI_TR("Command"), command->path);
  printf("%s: %s\n", CLI_TR("Usage"), command->usage);
  printf("%s: %s\n", CLI_TR("Summary"), CLI_TR(command->summary));
  printf("%s: %s\n", CLI_TR("Description"),
         CLI_TR(command->description));
  if (command->argument_count > 0) {
    printf("%s:\n", CLI_TR("Arguments"));
    for (size_t index = 0; index < command->argument_count; index++)
      print_argument_text(&command->arguments[index]);
  }
  if (command->option_count > 0) {
    printf("%s:\n", CLI_TR("Options"));
    for (size_t index = 0; index < command->option_count; index++) {
      const cli_option_metadata *option = &command->options[index];
      printf("  %s", option->name);
      if (option->value_name != NULL) printf(" %s", option->value_name);
      printf(" (%s): %s\n",
             option->required ? CLI_TR("required") : CLI_TR("optional"),
             CLI_TR(option->description));
      if (option->choice_count > 0) {
        printf("    %s: ", CLI_TR("Choices"));
        for (size_t choice = 0; choice < option->choice_count; choice++)
          printf("%s%s", choice == 0 ? "" : ", ", option->choices[choice]);
        putchar('\n');
      }
    }
  }
}

static void append_usage_text(char *buffer, size_t capacity, size_t *length,
                              const char *text) {
  if (*length >= capacity) return;
  int written = snprintf(buffer + *length, capacity - *length, "%s", text);
  if (written < 0) return;
  if ((size_t)written >= capacity - *length)
    *length = capacity - 1;
  else
    *length += (size_t)written;
}

static void format_command_list_entry(char *buffer, size_t capacity,
                                      const cli_command *command) {
  size_t length = 0;
  buffer[0] = '\0';
  append_usage_text(buffer, capacity, &length, command->path);
  for (size_t index = 0; index < command->argument_count; index++) {
    const cli_argument_metadata *argument = &command->arguments[index];
    append_usage_text(buffer, capacity, &length, " ");
    if (!argument->required) append_usage_text(buffer, capacity, &length, "[");
    append_usage_text(buffer, capacity, &length, argument->name);
    if (!argument->required) append_usage_text(buffer, capacity, &length, "]");
  }
  for (size_t index = 0; index < command->option_count; index++) {
    const cli_option_metadata *option = &command->options[index];
    if (!option->required)
      append_usage_text(buffer, capacity, &length, " [");
    else
      append_usage_text(buffer, capacity, &length, " ");
    append_usage_text(buffer, capacity, &length, option->name);
    if (option->value_name != NULL) {
      append_usage_text(buffer, capacity, &length, " ");
      append_usage_text(buffer, capacity, &length, option->value_name);
    }
    if (!option->required)
      append_usage_text(buffer, capacity, &length, "]");
  }
}

void cli_print_command_list(cli_output_format format) {
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"commands\":[", stdout);
    for (size_t index = 0; index < cli_command_count(); index++) {
      if (index != 0) fputc(',', stdout);
      char entry[512];
      format_command_list_entry(entry, sizeof(entry), cli_command_at(index));
      cli_write_json_string(stdout, entry);
    }
    fputs("]}\n", stdout);
    return;
  }

  printf("%s\n", CLI_TR("Available commands:"));
  for (size_t index = 0; index < cli_command_count(); index++) {
    const cli_command *command = cli_command_at(index);
    printf("  %-58s %s\n", command->usage, CLI_TR(command->summary));
  }
}

void cli_print_command_description(cli_output_format format, int argc,
                                   char *const argv[]) {
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"commands\":", stdout);
    write_command_array(stdout, argc, argv);
    fputs("}\n", stdout);
    return;
  }

  if (argc == 0) {
    printf("%s\n", CLI_TR("Command metadata:"));
    for (size_t index = 0; index < cli_command_count(); index++) {
      print_command_text(cli_command_at(index));
      if (index + 1 < cli_command_count()) putchar('\n');
    }
    return;
  }
  for (size_t index = 0; index < cli_command_count(); index++) {
    const cli_command *command = cli_command_at(index);
    if (command_is_selected(command, argc, argv)) print_command_text(command);
  }
}

void cli_print_command_help(cli_output_format format, int argc,
                            char *const argv[]) {
  size_t matched_words = 0;
  const cli_command *matched = cli_command_match(argc, argv, &matched_words);
  const bool single_command = matched != NULL;
  const char *usage = "Usage: plainroot-ctl [--json] COMMAND";
  char group_usage[512];
  if (single_command) {
    usage = matched->usage;
  } else if (argc > 0) {
    int length = snprintf(group_usage, sizeof(group_usage),
                          "plainroot-ctl [--json]");
    for (int index = 0; index < argc && length > 0 &&
                        (size_t)length < sizeof(group_usage); index++)
      length += snprintf(group_usage + length, sizeof(group_usage) - (size_t)length,
                         " %s", argv[index]);
    if (length > 0 && (size_t)length < sizeof(group_usage))
      (void)snprintf(group_usage + length,
                     sizeof(group_usage) - (size_t)length, " COMMAND");
    usage = group_usage;
  }

  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"help\":{\"usage\":", stdout);
    cli_write_json_string(stdout, usage);
    fputs(",\"commands\":", stdout);
    if (single_command) {
      fputc('[', stdout);
      write_command_metadata(stdout, matched);
      fputc(']', stdout);
    } else {
      write_command_array(stdout, argc, argv);
    }
    fputs("}}\n", stdout);
    return;
  }

  printf("%s: %s\n", CLI_TR("Usage"), usage);
  if (single_command) {
    print_command_text(matched);
    return;
  }
  if (argc == 0)
    printf("%s\n", CLI_TR("Use --help after a command for details."));
  else
    printf("%s\n", CLI_TR("Commands:"));
  for (size_t index = 0; index < cli_command_count(); index++) {
    const cli_command *command = cli_command_at(index);
    if (!command_is_selected(command, argc, argv)) continue;
    printf("  %-58s %s\n", command->usage, CLI_TR(command->summary));
  }
  (void)matched_words;
}

void cli_print_version(cli_output_format format) {
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"version\":", stdout);
    cli_write_json_string(stdout, PLAINROOT_CLI_VERSION);
    fputs("}\n", stdout);
  } else {
    printf("plainroot-ctl %s\n", PLAINROOT_CLI_VERSION);
  }
}

void cli_print_setting_keys(cli_output_format format, const char *const *keys,
                            size_t count) {
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"settings\":[", stdout);
    for (size_t index = 0; index < count; index++) {
      if (index != 0) putchar(',');
      cli_write_json_string(stdout, keys[index]);
    }
    fputs("]}\n", stdout);
    return;
  }

  printf("%s\n", CLI_TR("Supported settings:"));
  for (size_t index = 0; index < count; index++)
    printf("  %s\n", keys[index]);
}

void cli_print_settings_values(cli_output_format format,
                               const char *const *keys,
                               const char *const *values, size_t count) {
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"settings\":[", stdout);
    for (size_t index = 0; index < count; index++) {
      if (index != 0) putchar(',');
      fputs("{\"key\":", stdout);
      cli_write_json_string(stdout, keys[index]);
      fputs(",\"value\":", stdout);
      cli_write_json_string(stdout, values[index]);
      putchar('}');
    }
    fputs("]}\n", stdout);
    return;
  }

  for (size_t index = 0; index < count; index++)
    printf(CLI_TR("%s: %s\n"), keys[index],
           values[index][0] == '\0' ? CLI_TR("<unset>") : values[index]);
}

void cli_print_setting(cli_output_format format, const char *key,
                       const char *value, bool updated) {
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"setting\":", stdout);
    cli_write_json_string(stdout, key);
    fputs(",\"value\":", stdout);
    cli_write_json_string(stdout, value);
    printf(",\"updated\":%s}\n", updated ? "true" : "false");
    return;
  }

  const char *display_value = value[0] == '\0' ? CLI_TR("<unset>") : value;
  if (updated)
    printf(CLI_TR("Updated %s: %s\n"), key, display_value);
  else
    printf(CLI_TR("%s: %s\n"), key, display_value);
}

void cli_print_wallpaper(cli_output_format format, const char *output_name,
                         const char *path, bool updated) {
  if (format == CLI_OUTPUT_JSON) {
    printf("{\"schema_version\":1,\"output\":");
    cli_write_json_string(stdout, output_name);
    fputs(",\"wallpaper\":", stdout);
    cli_write_json_string(stdout, path);
    printf(",\"updated\":%s}\n", updated ? "true" : "false");
    return;
  }

  const char *display_path = path[0] == '\0' ? CLI_TR("<unset>") : path;
  if (updated)
    printf(CLI_TR("Updated wallpaper for %s: %s\n"), output_name,
           display_path);
  else
    printf(CLI_TR("Wallpaper for %s: %s\n"), output_name, display_path);
}

void cli_print_wallpaper_state(
    cli_output_format format, const char *output_name,
    const plainroot_settings_wallpaper_state_v1 *state,
    const char *image_path, const char *solid_color, bool updated) {
  const char *assignment = state->assignment_kind ==
          PLAINROOT_SETTINGS_WALLPAPER_IMAGE ? "image" :
      state->assignment_kind == PLAINROOT_SETTINGS_WALLPAPER_SOLID ? "solid" :
      "none";
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"wallpaper\":{\"output\":", stdout);
    cli_write_json_string(stdout, output_name);
    fputs(",\"assignment\":", stdout);
    cli_write_json_string(stdout, assignment);
    fputs(",\"image_path\":", stdout);
    cli_write_json_string(stdout, image_path);
    fputs(",\"solid_color\":", stdout);
    cli_write_json_string(stdout, solid_color);
    fprintf(stdout,
            ",\"audio_reactive_enabled\":%s,\"audio_gain\":%.17g,"
            "\"revision\":%llu},\"updated\":%s}\n",
            state->audio_reactive_enabled ? "true" : "false",
            state->audio_gain, (unsigned long long)state->revision,
            updated ? "true" : "false");
    return;
  }

  printf(CLI_TR("Wallpaper state for %s:\n"), output_name);
  printf(CLI_TR("  Assignment: %s\n"), assignment);
  if (image_path[0] != '\0')
    printf(CLI_TR("  Image: %s\n"), image_path);
  if (solid_color[0] != '\0')
    printf(CLI_TR("  Color: %s\n"), solid_color);
  printf(CLI_TR("  Brightness reactivity: %s\n"),
         state->audio_reactive_enabled ? CLI_TR("on") : CLI_TR("off"));
  printf(CLI_TR("  Effect gain: %.2f\n"), state->audio_gain);
  printf(CLI_TR("  Revision: %llu\n"),
         (unsigned long long)state->revision);
  if (updated) printf("%s\n", CLI_TR("Update accepted."));
}

void cli_print_visualizer_state(
    cli_output_format format,
    const plainroot_settings_visualizer_state_v1 *state,
    const char *output_name, const char *source_node_name,
    const char *accent_color, bool updated) {
  static const char *const source_names[] = {
      "default-output-monitor", "input", "output-monitor"};
  static const char *const view_names[] = {
      "bars", "wave", "wave_line", "spectrum_waves"};
  const char *source = state->source_kind <
          sizeof(source_names) / sizeof(source_names[0])
      ? source_names[state->source_kind] : "unknown";
  const char *view = state->view < sizeof(view_names) / sizeof(view_names[0])
      ? view_names[state->view] : "unknown";
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"visualizer\":{\"enabled\":", stdout);
    fputs(state->enabled ? "true" : "false", stdout);
    fputs(",\"output\":", stdout);
    cli_write_json_string(stdout, output_name);
    fputs(",\"source_kind\":", stdout);
    cli_write_json_string(stdout, source);
    fputs(",\"source_node_name\":", stdout);
    cli_write_json_string(stdout, source_node_name);
    fputs(",\"view\":", stdout);
    cli_write_json_string(stdout, view);
    fprintf(stdout, ",\"gain\":%.17g,\"accent_color\":", state->gain);
    cli_write_json_string(stdout, accent_color);
    fprintf(stdout, ",\"bar_count\":%u,\"revision\":%llu},"
                    "\"updated\":%s}\n",
            state->bar_count, (unsigned long long)state->revision,
            updated ? "true" : "false");
    return;
  }

  printf("%s\n", CLI_TR("Visualizer settings:"));
  printf(CLI_TR("  Enabled: %s\n"),
         state->enabled ? CLI_TR("yes") : CLI_TR("no"));
  printf(CLI_TR("  Output: %s\n"),
         output_name[0] == '\0' ? CLI_TR("default output") : output_name);
  printf(CLI_TR("  Source: %s\n"), source);
  if (source_node_name[0] != '\0')
    printf(CLI_TR("  Source node: %s\n"), source_node_name);
  printf(CLI_TR("  View: %s\n"), view);
  printf(CLI_TR("  Gain: %.2f\n"), state->gain);
  printf(CLI_TR("  Accent color: %s\n"),
         accent_color[0] == '\0' ? CLI_TR("theme accent") : accent_color);
  printf(CLI_TR("  Bar count: %u\n"), state->bar_count);
  printf(CLI_TR("  Revision: %llu\n"),
         (unsigned long long)state->revision);
  if (updated) printf("%s\n", CLI_TR("Update accepted."));
}

int cli_print_error(cli_output_format format, int exit_code, const char *code,
                    const char *message) {
  if (format == CLI_OUTPUT_JSON) {
    fprintf(stderr, "{\"schema_version\":1,\"error\":{\"code\":");
    cli_write_json_string(stderr, code);
    fputs(",\"message\":", stderr);
    cli_write_json_string(stderr, message);
    fputs("}}\n", stderr);
  } else {
    fprintf(stderr, "plainroot-ctl: %s\n", message);
  }
  return exit_code;
}

int cli_report_settings_result(cli_output_format format,
                               plainroot_settings_result_v1 result) {
  if (result == PLAINROOT_SETTINGS_RESULT_OK) return CLI_EXIT_OK;
  if (result == PLAINROOT_SETTINGS_RESULT_INVALID_ARGUMENT)
    return cli_print_error(format, CLI_EXIT_USAGE, "invalid_argument",
                           CLI_TR("Invalid setting or command argument."));
  if (result == PLAINROOT_SETTINGS_RESULT_BUFFER_TOO_SMALL)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "value_too_large",
                           CLI_TR("Value exceeds the supported size."));
  if (result == PLAINROOT_SETTINGS_RESULT_SERVICE_UNAVAILABLE)
    return cli_print_error(format, CLI_EXIT_SERVICE_UNAVAILABLE,
                           "service_unavailable",
                           CLI_TR("Settings service is unavailable."));
  if (result == PLAINROOT_SETTINGS_RESULT_TIMEOUT)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "timeout",
                           CLI_TR("The request timed out."));
  if (result == PLAINROOT_SETTINGS_RESULT_PERMISSION_DENIED)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                           "permission_denied", CLI_TR("Permission denied."));
  if (result == PLAINROOT_SETTINGS_RESULT_STORAGE_FAILURE)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "storage_failure",
                           CLI_TR("Settings storage failed."));
  if (result == PLAINROOT_SETTINGS_RESULT_CONFLICT)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "conflict",
                           CLI_TR("The settings changed during the operation; try again."));
  return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "operation_failed",
                         CLI_TR("Settings operation failed."));
}
