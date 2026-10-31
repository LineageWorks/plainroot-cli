#include "cli.h"

#include <stdlib.h>
#include <string.h>

static int report_catalog_error(cli_output_format format) {
  return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                         "wallpaper_catalog_failed",
                         CLI_TR("Could not list available wallpapers."));
}

int cli_run_appearance_wallpapers(int argc, char *const argv[],
                                  cli_output_format format) {
  uint32_t location = PLAINROOT_APPEARANCE_WALLPAPER_LOCATION_ALL_V1;
  for (int index = 0; index + 1 < argc; index++) {
    if (strcmp(argv[index], "--location") != 0) continue;
    if (strcmp(argv[index + 1], "system") == 0)
      location = PLAINROOT_APPEARANCE_WALLPAPER_LOCATION_SYSTEM_V1;
    else if (strcmp(argv[index + 1], "home") == 0)
      location = PLAINROOT_APPEARANCE_WALLPAPER_LOCATION_HOME_V1;
    else
      location = PLAINROOT_APPEARANCE_WALLPAPER_LOCATION_ALL_V1;
  }

  plainroot_appearance_wallpaper_catalog_v1 *catalog = NULL;
  char error[512] = {0};
  if (plainroot_appearance_wallpaper_catalog_create_v1(
          location, &catalog, error, sizeof(error)) !=
      PLAINROOT_APPEARANCE_RESULT_OK)
    return report_catalog_error(format);

  const size_t count =
      plainroot_appearance_wallpaper_catalog_count_v1(catalog);
  plainroot_appearance_wallpaper_v1 *wallpapers =
      count == 0 ? NULL : calloc(count, sizeof(*wallpapers));
  if (count > 0 && wallpapers == NULL) {
    plainroot_appearance_wallpaper_catalog_destroy_v1(catalog);
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "out_of_memory",
                           CLI_TR("Not enough memory to list wallpapers."));
  }

  for (size_t index = 0; index < count; index++) {
    wallpapers[index].struct_size = sizeof(wallpapers[index]);
    if (plainroot_appearance_wallpaper_catalog_get_v1(
            catalog, index, &wallpapers[index]) !=
        PLAINROOT_APPEARANCE_RESULT_OK) {
      free(wallpapers);
      plainroot_appearance_wallpaper_catalog_destroy_v1(catalog);
      return report_catalog_error(format);
    }
  }

  cli_print_appearance_wallpapers(format, location, wallpapers, count);
  free(wallpapers);
  plainroot_appearance_wallpaper_catalog_destroy_v1(catalog);
  return CLI_EXIT_OK;
}
