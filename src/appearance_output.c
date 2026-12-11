#include "cli.h"
#include "json_output.h"

#include <glib.h>
#include <stdio.h>

static const char *const appearance_color_names[] = {
    "primary", "on_primary", "primary_container", "on_primary_container",
    "secondary", "on_secondary", "secondary_container",
    "on_secondary_container", "tertiary", "on_tertiary",
    "tertiary_container", "on_tertiary_container", "error", "on_error",
    "error_container", "on_error_container", "surface", "on_surface",
    "surface_variant", "on_surface_variant", "surface_dim",
    "surface_bright", "surface_container_lowest", "surface_container_low",
    "surface_container", "surface_container_high",
    "surface_container_highest", "outline", "outline_variant",
    "inverse_surface", "inverse_on_surface", "inverse_primary", "shadow",
    "scrim", "surface_tint", "primary_fixed", "primary_fixed_dim",
    "on_primary_fixed", "on_primary_fixed_variant", "secondary_fixed",
    "secondary_fixed_dim", "on_secondary_fixed",
    "on_secondary_fixed_variant", "tertiary_fixed", "tertiary_fixed_dim",
    "on_tertiary_fixed", "on_tertiary_fixed_variant",
};

static const char *const appearance_status_names[] = {
    "success", "on_success", "success_container", "on_success_container",
    "warning", "on_warning", "warning_container", "on_warning_container",
    "info", "on_info", "info_container", "on_info_container",
};

static const char *const appearance_apply_target_names[] = {
    NULL, "theme_bundle", "gtk_theme", "terminal_themes", "terminal_theme",
    "settings", "wallpaper",
};

static unsigned char color_channel(float value) {
  if (value <= 0.0F) return 0;
  if (value >= 1.0F) return 255;
  return (unsigned char)(value * 255.0F + 0.5F);
}

static void format_color(const float *rgba, char output[10]) {
  snprintf(output, 10, "#%02X%02X%02X%02X", color_channel(rgba[0]),
           color_channel(rgba[1]), color_channel(rgba[2]),
           color_channel(rgba[3]));
}

static const char *apply_target_label(uint32_t target) {
  switch (target) {
    case PLAINROOT_APPEARANCE_APPLY_TARGET_THEME_BUNDLE:
      return CLI_TR("Theme bundle");
    case PLAINROOT_APPEARANCE_APPLY_TARGET_GTK_THEME:
      return CLI_TR("GTK theme");
    case PLAINROOT_APPEARANCE_APPLY_TARGET_TERMINAL_THEMES:
      return CLI_TR("Terminal themes");
    case PLAINROOT_APPEARANCE_APPLY_TARGET_WEZTERM_THEME:
      return CLI_TR("Terminal theme");
    case PLAINROOT_APPEARANCE_APPLY_TARGET_SETTINGS:
      return CLI_TR("Settings");
    case PLAINROOT_APPEARANCE_APPLY_TARGET_WALLPAPER:
      return CLI_TR("Wallpaper");
    default: return CLI_TR("Unknown target");
  }
}

static const char *apply_status_label(uint32_t status) {
  switch (status) {
    case PLAINROOT_APPEARANCE_APPLY_NOT_ATTEMPTED:
      return CLI_TR("Not attempted");
    case PLAINROOT_APPEARANCE_APPLY_SUCCEEDED:
      return CLI_TR("Succeeded");
    case PLAINROOT_APPEARANCE_APPLY_FAILED:
      return CLI_TR("Failed");
    case PLAINROOT_APPEARANCE_APPLY_NOT_REQUESTED:
      return CLI_TR("Not requested");
    default: return CLI_TR("Unknown status");
  }
}

static void write_apply_outcomes(FILE *stream,
                                 const plainroot_appearance_apply_report_v1 *report) {
  fputc('[', stream);
  if (report != NULL) {
    for (uint32_t index = 0; index < report->outcome_count; index++) {
      const plainroot_appearance_apply_outcome_v1 *outcome =
          &report->outcomes[index];
      if (index != 0) fputc(',', stream);
      const uint32_t target = outcome->target;
      const char *name = target < sizeof(appearance_apply_target_names) /
                                      sizeof(appearance_apply_target_names[0])
                             ? appearance_apply_target_names[target]
                             : NULL;
      fputs("{\"target\":", stream);
      if (name == NULL)
        cli_write_json_string(stream, "unknown");
      else
        cli_write_json_string(stream, name);
      fputs(",\"status\":", stream);
      static const char *const statuses[] = {
          "not_attempted", "succeeded", "failed", "not_requested"};
      if (outcome->status < sizeof(statuses) / sizeof(statuses[0]))
        cli_write_json_string(stream, statuses[outcome->status]);
      else
        cli_write_json_string(stream, "unknown");
      fputc('}', stream);
    }
  }
  fputc(']', stream);
}

void cli_print_appearance_preview(
    cli_output_format format,
    const plainroot_appearance_selection_v1 *selection,
    const plainroot_appearance_theme_snapshot_v1 *theme,
    const char *theme_id) {
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"operation\":\"appearance.preview\",\"theme_id\":", stdout);
    cli_write_json_string(stdout, theme_id);
    fputs(",\"source\":", stdout);
    cli_write_json_string(stdout,
                      plainroot_appearance_palette_source_id_v1(selection->source));
    fputs(",\"profile\":", stdout);
    cli_write_json_string(stdout,
                      plainroot_appearance_style_profile_id_v1(selection->profile));
    fputs(",\"variant\":", stdout);
    cli_write_json_string(stdout, selection->variant == PLAINROOT_APPEARANCE_VARIANT_LIGHT_V1
                                  ? "light" : "dark");
    fputs(",\"palette_strategy\":", stdout);
    cli_write_json_string(stdout,
                      plainroot_appearance_palette_strategy_id_v1(selection->palette_strategy));
    fputs(",\"wallpaper_content_id\":", stdout);
    if (selection->wallpaper_content_id == NULL)
      fputs("null", stdout);
    else
      cli_write_json_string(stdout, selection->wallpaper_content_id);
    fputs(",\"colors\":{", stdout);
    for (size_t index = 0;
         index < PLAINROOT_APPEARANCE_COLOR_ROLE_COUNT_V1; index++) {
      if (index != 0) fputc(',', stdout);
      cli_write_json_string(stdout, appearance_color_names[index]);
      fputc(':', stdout);
      char color[10];
      format_color(theme->colors[index], color);
      cli_write_json_string(stdout, color);
    }
    for (size_t index = 0;
         index < PLAINROOT_APPEARANCE_STATUS_COLOR_ROLE_COUNT_V1; index++) {
      fputc(',', stdout);
      cli_write_json_string(stdout, appearance_status_names[index]);
      fputc(':', stdout);
      char color[10];
      format_color(theme->status_colors[index], color);
      cli_write_json_string(stdout, color);
    }
    fputs("}}\n", stdout);
    return;
  }

  printf("%s\n", CLI_TR("Appearance theme preview"));
  printf("%s: %s\n", CLI_TR("Theme ID"), theme_id);
  printf("%s: %s\n", CLI_TR("Source"),
         plainroot_appearance_palette_source_id_v1(selection->source));
  printf("%s: %s\n", CLI_TR("Profile"),
         plainroot_appearance_style_profile_id_v1(selection->profile));
  printf("%s: %s\n", CLI_TR("Variant"),
         selection->variant == PLAINROOT_APPEARANCE_VARIANT_LIGHT_V1
             ? "light" : "dark");
  char primary[10];
  format_color(theme->colors[PLAINROOT_APPEARANCE_COLOR_PRIMARY_V1], primary);
  printf("%s: %s\n", CLI_TR("Primary color"), primary);
  printf("%s:\n", CLI_TR("Semantic colors"));
  for (size_t index = 0;
       index < PLAINROOT_APPEARANCE_COLOR_ROLE_COUNT_V1; index++) {
    char color[10];
    format_color(theme->colors[index], color);
    printf("  %s: %s\n", appearance_color_names[index], color);
  }
  for (size_t index = 0;
       index < PLAINROOT_APPEARANCE_STATUS_COLOR_ROLE_COUNT_V1; index++) {
    char color[10];
    format_color(theme->status_colors[index], color);
    printf("  %s: %s\n", appearance_status_names[index], color);
  }
}

void cli_print_appearance_apply_result(
    cli_output_format format, bool succeeded,
    const plainroot_appearance_selection_v1 *selection,
    const char *theme_id, const char *output_name,
    const plainroot_appearance_apply_report_v1 *report,
    const char *error_code, const char *message, const char *detail) {
  g_autofree char *combined_message = NULL;
  if (!succeeded && detail != NULL && detail[0] != '\0') {
    g_autofree char *valid_detail = g_utf8_make_valid(detail, -1);
    if (g_strcmp0(message, valid_detail) != 0) {
      combined_message = g_strconcat(message, "\n", valid_detail, NULL);
      message = combined_message;
    }
  }

  FILE *stream = succeeded ? stdout : stderr;
  if (format == CLI_OUTPUT_JSON) {
    fprintf(stream, "{\"schema_version\":1,\"operation\":\"appearance.apply\",\"applied\":%s,\"theme_id\":",
            succeeded ? "true" : "false");
    cli_write_json_string(stream, theme_id == NULL ? "" : theme_id);
    fputs(",\"source\":", stream);
    cli_write_json_string(stream,
                      plainroot_appearance_palette_source_id_v1(selection->source));
    fputs(",\"output\":", stream);
    if (output_name == NULL || output_name[0] == '\0')
      fputs("null", stream);
    else
      cli_write_json_string(stream, output_name);
    fputs(",\"outcomes\":", stream);
    write_apply_outcomes(stream, report);
    if (!succeeded) {
      fputs(",\"error\":{\"code\":", stream);
      cli_write_json_string(stream, error_code);
      fputs(",\"message\":", stream);
      cli_write_json_string(stream, message);
      fputc('}', stream);
    }
    fputs("}\n", stream);
    return;
  }

  fprintf(stream, "%s: %s\n", succeeded ? CLI_TR("Applied appearance")
                                         : CLI_TR("Appearance apply failed"),
          theme_id == NULL ? "" : theme_id);
  if (output_name != NULL && output_name[0] != '\0')
    fprintf(stream, "%s: %s\n", CLI_TR("Output"), output_name);
  if (report != NULL) {
    for (uint32_t index = 0; index < report->outcome_count; index++)
      fprintf(stream, "  %s: %s\n",
              apply_target_label(report->outcomes[index].target),
              apply_status_label(report->outcomes[index].status));
  }
  if (!succeeded) {
    fprintf(stream, "%s\n", message);
  }
}

static const char *wallpaper_location_id(uint32_t location) {
  switch (location) {
    case PLAINROOT_APPEARANCE_WALLPAPER_LOCATION_HOME_V1: return "home";
    case PLAINROOT_APPEARANCE_WALLPAPER_LOCATION_SYSTEM_V1: return "system";
    default: return "all";
  }
}

static const char *wallpaper_location_label(uint32_t location) {
  switch (location) {
    case PLAINROOT_APPEARANCE_WALLPAPER_LOCATION_HOME_V1:
      return CLI_TR("Home");
    case PLAINROOT_APPEARANCE_WALLPAPER_LOCATION_SYSTEM_V1:
      return CLI_TR("System");
    default: return CLI_TR("Unknown");
  }
}

void cli_print_appearance_wallpapers(
    cli_output_format format, uint32_t requested_location,
    const plainroot_appearance_wallpaper_v1 *wallpapers, size_t count) {
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"operation\":\"appearance.wallpapers\",\"location\":", stdout);
    cli_write_json_string(stdout, wallpaper_location_id(requested_location));
    fputs(",\"wallpapers\":[", stdout);
    for (size_t index = 0; index < count; index++) {
      if (index != 0) fputc(',', stdout);
      fputs("{\"path\":", stdout);
      cli_write_json_string(stdout, wallpapers[index].path);
      fputs(",\"label\":", stdout);
      cli_write_json_string(stdout, wallpapers[index].label);
      fputs(",\"location\":", stdout);
      cli_write_json_string(
          stdout, wallpaper_location_id(wallpapers[index].location));
      fputc('}', stdout);
    }
    fputs("]}\n", stdout);
    return;
  }

  if (count == 0) {
    printf("%s\n", CLI_TR("No wallpapers were found."));
    return;
  }
  printf(CLI_TR("Available wallpapers: %zu\n"), count);
  for (size_t index = 0; index < count; index++) {
    printf("%s: %s\n", wallpaper_location_label(wallpapers[index].location),
           wallpapers[index].label);
    printf("  %s\n", wallpapers[index].path);
  }
}
