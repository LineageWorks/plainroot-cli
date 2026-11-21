#include "commands.h"

#include <plainroot/plugins/client.h>
#include <stdio.h>
#include <string.h>

int cli_run_widgets_edit(const char *state, cli_output_format format) {
  const bool query = strcmp(state, "status") == 0;
  int enabled = strcmp(state, "on") == 0;
  const plainroot_plugins_edit_result_v1 result = query
      ? plainroot_plugins_get_edit_mode_v1(&enabled)
      : plainroot_plugins_set_edit_mode_v1(enabled);
  if (result == PLAINROOT_PLUGINS_EDIT_UNAVAILABLE)
    return cli_print_error(format, CLI_EXIT_SERVICE_UNAVAILABLE, "widget_host_unavailable",
                           CLI_TR("The desktop widget host is unavailable."));
  if (result != PLAINROOT_PLUGINS_EDIT_OK)
    return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "widget_edit_mode_failed",
                           CLI_TR("Could not control desktop widget edit mode."));

  if (format == CLI_OUTPUT_JSON)
    printf("{\"schema_version\":1,\"enabled\":%s}\n", enabled ? "true" : "false");
  else
    puts(enabled ? CLI_TR("Desktop widget edit mode is on.") :
                   CLI_TR("Desktop widget edit mode is off."));
  return CLI_EXIT_OK;
}
