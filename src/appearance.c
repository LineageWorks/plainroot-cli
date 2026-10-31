#include "commands.h"

#include <plainroot/image/image.h>

#include <string.h>

typedef struct {
  uint32_t source;
  uint32_t profile;
  uint32_t variant;
  uint32_t strategy;
  const char *wallpaper_path;
  const char *output_name;
  bool strategy_was_set;
} appearance_arguments;

static const char *option_value(int argc, char *const argv[],
                                const char *option_name) {
  for (int index = 0; index + 1 < argc; index++)
    if (strcmp(argv[index], option_name) == 0) return argv[index + 1];
  return NULL;
}

static bool parse_selection(int argc, char *const argv[],
                            appearance_arguments *parsed) {
  const char *source = option_value(argc, argv, "--source");
  const char *variant = option_value(argc, argv, "--variant");
  const char *profile = option_value(argc, argv, "--profile");
  const char *strategy = option_value(argc, argv, "--strategy");
  parsed->wallpaper_path = option_value(argc, argv, "--wallpaper");
  parsed->output_name = option_value(argc, argv, "--output");
  parsed->strategy_was_set = strategy != NULL;

  if (source == NULL) return false;
  if (strcmp(source, "nord") == 0)
    parsed->source = PLAINROOT_APPEARANCE_PALETTE_NORD_V1;
  else if (strcmp(source, "solarized") == 0)
    parsed->source = PLAINROOT_APPEARANCE_PALETTE_SOLARIZED_V1;
  else if (strcmp(source, "wallpaper") == 0)
    parsed->source = PLAINROOT_APPEARANCE_PALETTE_WALLPAPER_V1;
  else
    return false;

  parsed->profile = PLAINROOT_APPEARANCE_PROFILE_DEFAULT_V1;
  if (profile != NULL) {
    if (strcmp(profile, "default") == 0)
      parsed->profile = PLAINROOT_APPEARANCE_PROFILE_DEFAULT_V1;
    else if (strcmp(profile, "retro") == 0)
      parsed->profile = PLAINROOT_APPEARANCE_PROFILE_RETRO_V1;
    else if (strcmp(profile, "modern") == 0)
      parsed->profile = PLAINROOT_APPEARANCE_PROFILE_MODERN_V1;
    else if (strcmp(profile, "compact") == 0)
      parsed->profile = PLAINROOT_APPEARANCE_PROFILE_COMPACT_V1;
    else
      return false;
  }

  parsed->variant = PLAINROOT_APPEARANCE_VARIANT_DARK_V1;
  if (variant != NULL) {
    if (strcmp(variant, "light") == 0)
      parsed->variant = PLAINROOT_APPEARANCE_VARIANT_LIGHT_V1;
    else if (strcmp(variant, "dark") == 0)
      parsed->variant = PLAINROOT_APPEARANCE_VARIANT_DARK_V1;
    else
      return false;
  }

  parsed->strategy = PLAINROOT_APPEARANCE_STRATEGY_BALANCED_V1;
  if (strategy != NULL) {
    if (strcmp(strategy, "balanced") == 0)
      parsed->strategy = PLAINROOT_APPEARANCE_STRATEGY_BALANCED_V1;
    else if (strcmp(strategy, "dominant") == 0)
      parsed->strategy = PLAINROOT_APPEARANCE_STRATEGY_DOMINANT_V1;
    else if (strcmp(strategy, "vivid") == 0)
      parsed->strategy = PLAINROOT_APPEARANCE_STRATEGY_VIVID_V1;
    else
      return false;
  }
  return true;
}

static int invalid_selection(cli_output_format format) {
  return cli_print_error(
      format, CLI_EXIT_USAGE, "invalid_argument",
      CLI_TR("Invalid arguments. Use --help for command usage."));
}

static bool load_wallpaper_palette(
    const char *path, uint32_t strategy,
    plainroot_appearance_wallpaper_palette_v1 *palette,
    plainroot_image **loaded_image, char *error, size_t error_size) {
  *loaded_image = NULL;
  if (plainroot_image_load_file_v1(path, loaded_image, error, error_size) !=
      PLAINROOT_IMAGE_RESULT_OK)
    return false;

  plainroot_image_data_v1 image_data = {0};
  image_data.struct_size = sizeof(image_data);
  const plainroot_image_result_v1 image_result =
      plainroot_image_get_data_v1(*loaded_image, &image_data);
  if (image_result != PLAINROOT_IMAGE_RESULT_OK) {
    plainroot_image_destroy(*loaded_image);
    *loaded_image = NULL;
    return false;
  }

  palette->struct_size = sizeof(*palette);
  const plainroot_appearance_result_v1 palette_result =
      plainroot_appearance_extract_wallpaper_palette_v1(
          image_data.width, image_data.height, image_data.row_stride,
          image_data.rgba, image_data.byte_count, strategy, palette, error,
          error_size);
  if (palette_result != PLAINROOT_APPEARANCE_RESULT_OK) {
    plainroot_image_destroy(*loaded_image);
    *loaded_image = NULL;
    return false;
  }
  return true;
}

static void make_selection(
    const appearance_arguments *arguments,
    const plainroot_appearance_wallpaper_palette_v1 *palette,
    plainroot_appearance_selection_v1 *selection) {
  selection->struct_size = sizeof(*selection);
  selection->source = arguments->source;
  selection->profile = arguments->profile;
  selection->variant = arguments->variant;
  selection->palette_strategy = arguments->strategy;
  if (palette != NULL) {
    selection->wallpaper_content_id = palette->content_id;
    selection->wallpaper_label = arguments->wallpaper_path;
    selection->wallpaper_palette = palette->colors;
    selection->wallpaper_palette_count = palette->color_count;
  }
}

static const char *apply_failure_message(plainroot_appearance_result_v1 result) {
  switch (result) {
    case PLAINROOT_APPEARANCE_RESULT_CONFLICT:
      return CLI_TR("Appearance changed during the operation; review the current selection and try again.");
    case PLAINROOT_APPEARANCE_RESULT_SETTINGS_ERROR:
      return CLI_TR("Could not save appearance settings.");
    case PLAINROOT_APPEARANCE_RESULT_IO_ERROR:
      return CLI_TR("Appearance files could not be written.");
    default: return CLI_TR("Could not apply the appearance.");
  }
}

static const char *apply_failure_code(plainroot_appearance_result_v1 result) {
  switch (result) {
    case PLAINROOT_APPEARANCE_RESULT_CONFLICT: return "conflict";
    case PLAINROOT_APPEARANCE_RESULT_SETTINGS_ERROR: return "settings_failed";
    case PLAINROOT_APPEARANCE_RESULT_IO_ERROR: return "io_error";
    case PLAINROOT_APPEARANCE_RESULT_OUTPUT_REQUIRED: return "output_required";
    case PLAINROOT_APPEARANCE_RESULT_INVALID_ARGUMENT:
    case PLAINROOT_APPEARANCE_RESULT_INVALID_SELECTION:
      return "invalid_argument";
    default: return "appearance_failed";
  }
}

int cli_run_appearance(plainroot_settings_client *client,
                       cli_command_action action, int argc,
                       char *const argv[], cli_output_format format) {
  appearance_arguments arguments = {
      .profile = PLAINROOT_APPEARANCE_PROFILE_DEFAULT_V1,
      .variant = PLAINROOT_APPEARANCE_VARIANT_DARK_V1,
      .strategy = PLAINROOT_APPEARANCE_STRATEGY_BALANCED_V1,
  };
  if (!parse_selection(argc, argv, &arguments))
    return invalid_selection(format);

  const bool uses_wallpaper =
      arguments.source == PLAINROOT_APPEARANCE_PALETTE_WALLPAPER_V1;
  if (uses_wallpaper && arguments.wallpaper_path == NULL)
    return invalid_selection(format);
  if (!uses_wallpaper && arguments.wallpaper_path != NULL)
    return invalid_selection(format);
  if (!uses_wallpaper && arguments.strategy_was_set)
    return invalid_selection(format);
  if (action == CLI_COMMAND_APPEARANCE_PREVIEW &&
      arguments.output_name != NULL)
    return invalid_selection(format);

  plainroot_appearance_wallpaper_palette_v1 palette = {0};
  plainroot_image *loaded_image = NULL;
  char detail[1024] = {0};
  if (uses_wallpaper &&
      !load_wallpaper_palette(arguments.wallpaper_path, arguments.strategy,
                              &palette, &loaded_image, detail,
                              sizeof(detail))) {
    if (action == CLI_COMMAND_APPEARANCE_APPLY) {
      plainroot_appearance_selection_v1 failed_selection = {0};
      failed_selection.struct_size = sizeof(failed_selection);
      failed_selection.source = arguments.source;
      failed_selection.profile = arguments.profile;
      failed_selection.variant = arguments.variant;
      failed_selection.palette_strategy = arguments.strategy;
      cli_print_appearance_apply_result(
          format, false, &failed_selection, NULL, arguments.output_name, NULL,
          "wallpaper_load_failed",
          CLI_TR("Could not load the wallpaper image."),
          detail);
      return CLI_EXIT_OPERATION_FAILED;
    }
    return cli_print_error(
        format, CLI_EXIT_OPERATION_FAILED, "wallpaper_load_failed",
        CLI_TR("Could not load the wallpaper image."));
  }

  plainroot_appearance_selection_v1 selection = {0};
  make_selection(&arguments, uses_wallpaper ? &palette : NULL, &selection);
  plainroot_appearance_theme_snapshot_v1 theme = {0};
  theme.struct_size = sizeof(theme);
  detail[0] = '\0';
  const plainroot_appearance_result_v1 generated =
      plainroot_appearance_generate_theme_v1(&selection, &theme, detail,
                                             sizeof(detail));
  if (generated != PLAINROOT_APPEARANCE_RESULT_OK) {
    plainroot_image_destroy(loaded_image);
    if (action == CLI_COMMAND_APPEARANCE_APPLY) {
      cli_print_appearance_apply_result(
          format, false, &selection, NULL, arguments.output_name, NULL,
          "theme_generation_failed",
          CLI_TR("Could not generate the appearance theme."), detail);
      return CLI_EXIT_OPERATION_FAILED;
    }
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                           "theme_generation_failed",
                           CLI_TR("Could not generate the appearance theme."));
  }

  char theme_id[256] = {0};
  const plainroot_appearance_result_v1 identity_result =
      plainroot_appearance_theme_id_v1(&selection, theme_id,
                                       sizeof(theme_id));
  if (identity_result != PLAINROOT_APPEARANCE_RESULT_OK) {
    plainroot_image_destroy(loaded_image);
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                           "theme_identity_failed",
                           CLI_TR("Could not identify the generated theme."));
  }

  if (action == CLI_COMMAND_APPEARANCE_PREVIEW) {
    cli_print_appearance_preview(format, &selection, &theme, theme_id);
    plainroot_image_destroy(loaded_image);
    return CLI_EXIT_OK;
  }

  if (!uses_wallpaper && arguments.output_name != NULL) {
    plainroot_image_destroy(loaded_image);
    return invalid_selection(format);
  }

  char default_output[256] = {0};
  const char *output_name = arguments.output_name;
  if (uses_wallpaper && output_name == NULL) {
    char settings_error[512] = {0};
    const plainroot_settings_result_v1 settings_result =
        plainroot_settings_client_get_default_output_v1(
            client, default_output, sizeof(default_output), settings_error,
            sizeof(settings_error));
    const int settings_exit = cli_report_settings_result(format, settings_result);
    if (settings_exit != CLI_EXIT_OK) {
      plainroot_image_destroy(loaded_image);
      return settings_exit;
    }
    if (default_output[0] == '\0') {
      plainroot_image_destroy(loaded_image);
      return cli_print_error(
          format, CLI_EXIT_USAGE, "output_required",
          CLI_TR("No output was supplied and no default output is configured."));
    }
    output_name = default_output;
  }

  plainroot_appearance_plan *plan = NULL;
  detail[0] = '\0';
  plainroot_appearance_result_v1 result = plainroot_appearance_prepare_v1(
      &selection, uses_wallpaper ? output_name : NULL,
      uses_wallpaper ? arguments.wallpaper_path : NULL, &plan, detail,
      sizeof(detail));
  plainroot_appearance_apply_report_v1 report = {0};
  report.struct_size = sizeof(report);
  if (result == PLAINROOT_APPEARANCE_RESULT_OK)
    result = plainroot_appearance_apply_with_report_v1(
        plan, &report, detail, sizeof(detail));
  plainroot_appearance_plan_destroy_v1(plan);
  plainroot_image_destroy(loaded_image);

  if (result != PLAINROOT_APPEARANCE_RESULT_OK) {
    cli_print_appearance_apply_result(
        format, false, &selection, theme_id, output_name, &report,
        apply_failure_code(result), apply_failure_message(result), detail);
    return CLI_EXIT_OPERATION_FAILED;
  }
  cli_print_appearance_apply_result(format, true, &selection, theme_id,
                                    output_name, &report, NULL, NULL, NULL);
  return CLI_EXIT_OK;
}
