#include "cli.h"
#include "json_output.h"

#include <glib.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static plainroot_settings_result_v1 read_visualizer_state(
    plainroot_settings_client *client,
    plainroot_settings_visualizer_state_v1 *state, char *output_name,
    size_t output_size, char *source_node_name, size_t source_size,
    char *accent_color, size_t accent_size) {
  char error[512] = {0};
  state->struct_size = sizeof(*state);
  return plainroot_settings_client_get_visualizer_state_v1(
      client, state, output_name, output_size, source_node_name, source_size,
      accent_color, accent_size, error, sizeof(error));
}

static plainroot_settings_result_v1 write_visualizer_state(
    plainroot_settings_client *client,
    plainroot_settings_visualizer_state_v1 *state, const char *output_name,
    const char *source_node_name, const char *accent_color) {
  char error[512] = {0};
  uint64_t revision = state->revision;
  const plainroot_settings_result_v1 result =
      plainroot_settings_client_apply_visualizer_state_v1(
          client, state, output_name, source_node_name, accent_color,
          &revision, error, sizeof(error));
  if (result == PLAINROOT_SETTINGS_RESULT_OK) state->revision = revision;
  return result;
}

static bool valid_color(const char *value) {
  if (value == NULL || strlen(value) != 7 || value[0] != '#') return false;
  for (size_t index = 1; index < 7; index++)
    if (!g_ascii_isxdigit(value[index])) return false;
  return true;
}

static bool parse_gain(const char *value, double *gain) {
  char *end = NULL;
  errno = 0;
  const double parsed = g_ascii_strtod(value, &end);
  if (errno != 0 || end == value || *end != '\0' || !isfinite(parsed) ||
      parsed < 0.0 || parsed > 10.0)
    return false;
  *gain = parsed;
  return true;
}

static bool parse_count(const char *value, uint32_t *count) {
  if (value == NULL || value[0] == '\0') return false;
  char *end = NULL;
  errno = 0;
  const unsigned long parsed = strtoul(value, &end, 10);
  if (errno != 0 || end == value || *end != '\0' || parsed < 1 ||
      parsed > 1024)
    return false;
  *count = (uint32_t)parsed;
  return true;
}

int cli_run_visualizer_get(plainroot_settings_client *client,
                           cli_output_format format) {
  plainroot_settings_visualizer_state_v1 state = {0};
  char output_name[256] = {0};
  char source_node_name[256] = {0};
  char accent_color[16] = {0};
  const plainroot_settings_result_v1 result = read_visualizer_state(
      client, &state, output_name, sizeof(output_name), source_node_name,
      sizeof(source_node_name), accent_color, sizeof(accent_color));
  const int exit_code = cli_report_settings_result(format, result);
  if (exit_code != CLI_EXIT_OK) return exit_code;
  cli_print_visualizer_state(format, &state, output_name, source_node_name,
                             accent_color, false);
  return CLI_EXIT_OK;
}

int cli_run_visualizer_set(plainroot_settings_client *client, int argc,
                           char *const argv[], cli_output_format format) {
  const char *field = argv[0];
  const char *value = argv[1];
  const char *node_name = argc > 2 ? argv[2] : "";
  plainroot_settings_visualizer_state_v1 state = {0};
  char output_name[256] = {0};
  char source_node_name[256] = {0};
  char accent_color[16] = {0};
  plainroot_settings_result_v1 result = read_visualizer_state(
      client, &state, output_name, sizeof(output_name), source_node_name,
      sizeof(source_node_name), accent_color, sizeof(accent_color));
  if (result != PLAINROOT_SETTINGS_RESULT_OK)
    return cli_report_settings_result(format, result);

  if (strcmp(field, "enabled") == 0) {
    if (argc != 2 || (strcmp(value, "true") != 0 &&
                      strcmp(value, "false") != 0 &&
                      strcmp(value, "on") != 0 && strcmp(value, "off") != 0))
      goto invalid;
    state.update_mask = PLAINROOT_SETTINGS_VISUALIZER_FIELD_ENABLED;
    state.enabled = strcmp(value, "true") == 0 || strcmp(value, "on") == 0;
  } else if (strcmp(field, "output") == 0) {
    if (argc != 2) goto invalid;
    state.update_mask = PLAINROOT_SETTINGS_VISUALIZER_FIELD_OUTPUT;
    if (strcmp(value, "default") == 0)
      output_name[0] = '\0';
    else if (strlen(value) < sizeof(output_name))
      g_strlcpy(output_name, value, sizeof(output_name));
    else
      goto invalid;
  } else if (strcmp(field, "source") == 0) {
    state.update_mask = PLAINROOT_SETTINGS_VISUALIZER_FIELD_SOURCE;
    if (strcmp(value, "default") == 0 && argc == 2) {
      state.source_kind =
          PLAINROOT_SETTINGS_VISUALIZER_SOURCE_DEFAULT_OUTPUT_MONITOR;
      source_node_name[0] = '\0';
    } else if (strcmp(value, "input") == 0 && argc == 3 &&
               node_name[0] != '\0' &&
               strlen(node_name) < sizeof(source_node_name)) {
      state.source_kind = PLAINROOT_SETTINGS_VISUALIZER_SOURCE_INPUT_NODE;
      g_strlcpy(source_node_name, node_name, sizeof(source_node_name));
    } else if (strcmp(value, "output-monitor") == 0 && argc == 3 &&
               node_name[0] != '\0' &&
               strlen(node_name) < sizeof(source_node_name)) {
      state.source_kind =
          PLAINROOT_SETTINGS_VISUALIZER_SOURCE_OUTPUT_MONITOR_NODE;
      g_strlcpy(source_node_name, node_name, sizeof(source_node_name));
    } else {
      goto invalid;
    }
  } else if (strcmp(field, "view") == 0) {
    if (argc != 2) goto invalid;
    state.update_mask = PLAINROOT_SETTINGS_VISUALIZER_FIELD_VIEW;
    if (strcmp(value, "bars") == 0)
      state.view = PLAINROOT_SETTINGS_VISUALIZER_VIEW_BARS;
    else if (strcmp(value, "wave") == 0)
      state.view = PLAINROOT_SETTINGS_VISUALIZER_VIEW_WAVE;
    else if (strcmp(value, "wave_line") == 0)
      state.view = PLAINROOT_SETTINGS_VISUALIZER_VIEW_WAVE_LINE;
    else if (strcmp(value, "spectrum_waves") == 0)
      state.view = PLAINROOT_SETTINGS_VISUALIZER_VIEW_SPECTRUM_WAVES;
    else
      goto invalid;
  } else if (strcmp(field, "gain") == 0) {
    if (argc != 2 || !parse_gain(value, &state.gain)) goto invalid;
    state.update_mask = PLAINROOT_SETTINGS_VISUALIZER_FIELD_GAIN;
  } else if (strcmp(field, "accent-color") == 0) {
    if (argc != 2) goto invalid;
    state.update_mask = PLAINROOT_SETTINGS_VISUALIZER_FIELD_ACCENT_COLOR;
    if (strcmp(value, "default") == 0)
      accent_color[0] = '\0';
    else if (valid_color(value))
      g_strlcpy(accent_color, value, sizeof(accent_color));
    else
      goto invalid;
  } else if (strcmp(field, "bar-count") == 0) {
    if (argc != 2 || !parse_count(value, &state.bar_count)) goto invalid;
    state.update_mask = PLAINROOT_SETTINGS_VISUALIZER_FIELD_BAR_COUNT;
  } else {
    goto invalid;
  }

  result = write_visualizer_state(client, &state, output_name,
                                  source_node_name, accent_color);
  if (result != PLAINROOT_SETTINGS_RESULT_OK)
    return cli_report_settings_result(format, result);
  result = read_visualizer_state(client, &state, output_name,
                                 sizeof(output_name), source_node_name,
                                 sizeof(source_node_name), accent_color,
                                 sizeof(accent_color));
  if (result != PLAINROOT_SETTINGS_RESULT_OK)
    return cli_report_settings_result(format, result);
  cli_print_visualizer_state(format, &state, output_name, source_node_name,
                             accent_color, true);
  return CLI_EXIT_OK;

invalid:
  return cli_print_error(format, CLI_EXIT_USAGE, "invalid_argument",
                         CLI_TR("Invalid visualizer field value. Use --help for details."));
}

int cli_run_visualizer_sources(cli_output_format format) {
  char error[512] = {0};
  plainroot_audio_source_list *sources = NULL;
  const plainroot_audio_result result = plainroot_audio_source_list_discover_v1(
      &sources, error, sizeof(error));
  if (result != PLAINROOT_AUDIO_RESULT_OK)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                           "audio_source_discovery_failed",
                           CLI_TR("Could not discover audio sources."));

  const uint32_t count = plainroot_audio_source_list_count_v1(sources);
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"sources\":[", stdout);
    uint32_t written = 0;
    for (uint32_t index = 0; index < count; index++) {
      plainroot_audio_source_info_v1 source = {0};
      source.struct_size = sizeof(source);
      if (plainroot_audio_source_list_get_v1(sources, index, &source) !=
          PLAINROOT_AUDIO_RESULT_OK)
        continue;
      if (written++ != 0) fputc(',', stdout);
      fputs("{\"kind\":", stdout);
      cli_write_json_string(stdout,
          source.kind == PLAINROOT_AUDIO_SOURCE_INPUT_NODE
              ? "input" : "output-monitor");
      fputs(",\"node_name\":", stdout);
      cli_write_json_string(stdout, source.node_name);
      fputs(",\"display_name\":", stdout);
      cli_write_json_string(stdout, source.display_name);
      fputc('}', stdout);
    }
    fputs("]}\n", stdout);
  } else {
    printf("%s\n", CLI_TR("Available audio sources:"));
    if (count == 0) printf("%s\n", CLI_TR("No explicit sources found."));
    for (uint32_t index = 0; index < count; index++) {
      plainroot_audio_source_info_v1 source = {0};
      source.struct_size = sizeof(source);
      if (plainroot_audio_source_list_get_v1(sources, index, &source) !=
          PLAINROOT_AUDIO_RESULT_OK)
        continue;
      const char *kind = source.kind == PLAINROOT_AUDIO_SOURCE_INPUT_NODE
          ? "input" : "output-monitor";
      printf("  %s | %s | %s\n", kind, source.display_name,
             source.node_name);
    }
  }
  plainroot_audio_source_list_destroy_v1(sources);
  return CLI_EXIT_OK;
}
