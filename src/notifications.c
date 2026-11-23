#include "commands.h"

#include <plainroot/notifications/client.h>

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool parse_number(const char *text, int64_t min, int64_t max, int64_t *value) {
  if (*text == '\0' || text[strspn(text, "-0123456789")] != '\0') return false;
  char *end = NULL;
  errno = 0;
  const int64_t number = strtoimax(text, &end, 10);
  if (errno != 0 || *end != '\0' || number < min || number > max) return false;
  *value = number;
  return true;
}

static int report(cli_output_format format, plainroot_notifications_result_v1 result) {
  switch (result) {
    case PLAINROOT_NOTIFICATIONS_OK: return CLI_EXIT_OK;
    case PLAINROOT_NOTIFICATIONS_INVALID_ARGUMENT:
      return cli_print_error(format, CLI_EXIT_USAGE, "invalid_argument",
                             CLI_TR("Invalid notification arguments."));
    case PLAINROOT_NOTIFICATIONS_UNAVAILABLE:
      return cli_print_error(format, CLI_EXIT_SERVICE_UNAVAILABLE, "notification_unavailable",
                             CLI_TR("The notification service is unavailable."));
    default:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "notification_failed",
                             CLI_TR("The notification request failed."));
  }
}

int cli_run_notifications(cli_command_action action, int argc, char *const argv[],
                          cli_output_format format) {
  if (action == CLI_COMMAND_NOTIFY_CLOSE) {
    int64_t id;
    if (argc != 1 || !parse_number(argv[0], 1, UINT32_MAX, &id))
      return report(format, PLAINROOT_NOTIFICATIONS_INVALID_ARGUMENT);
    const int result = report(format, plainroot_notifications_close_v1((uint32_t)id));
    if (result == CLI_EXIT_OK && format == CLI_OUTPUT_JSON)
      printf("{\"id\":%" PRIu32 ",\"closed\":true}\n", (uint32_t)id);
    return result;
  }

  plainroot_notification_v2 request = {
    .struct_size = sizeof(request),
    .base = {
      .struct_size = sizeof(request.base),
      .expire_timeout_ms = -1, .urgency = PLAINROOT_NOTIFICATION_NORMAL,
    },
  };
  bool print_id = false;
  for (int i = 0; i < argc; ++i) {
    const char *arg = argv[i];
    int64_t value;
    if (strcmp(arg, "--print-id") == 0) {
      print_id = true;
    } else if (strcmp(arg, "--app-name") == 0) {
      request.base.application = argv[++i];
    } else if (strcmp(arg, "--desktop-entry") == 0) {
      request.desktop_entry = argv[++i];
    } else if (strcmp(arg, "--icon") == 0) {
      request.base.icon = argv[++i];
    } else if (strcmp(arg, "--urgency") == 0) {
      const char *level = argv[++i];
      request.base.urgency = strcmp(level, "low") == 0 ? PLAINROOT_NOTIFICATION_LOW
          : strcmp(level, "critical") == 0 ? PLAINROOT_NOTIFICATION_CRITICAL
          : PLAINROOT_NOTIFICATION_NORMAL;
    } else if (strcmp(arg, "--expire-time") == 0) {
      if (!parse_number(argv[++i], -1, INT32_MAX, &value))
        return report(format, PLAINROOT_NOTIFICATIONS_INVALID_ARGUMENT);
      request.base.expire_timeout_ms = (int32_t)value;
    } else if (strcmp(arg, "--replace-id") == 0) {
      if (!parse_number(argv[++i], 1, UINT32_MAX, &value))
        return report(format, PLAINROOT_NOTIFICATIONS_INVALID_ARGUMENT);
      request.base.replaces_id = (uint32_t)value;
    } else if (strncmp(arg, "--", 2) == 0) {
      return report(format, PLAINROOT_NOTIFICATIONS_INVALID_ARGUMENT);
    } else if (request.base.summary == NULL) {
      request.base.summary = arg;
    } else {
      request.base.body = arg;
    }
  }
  uint32_t id;
  const int result = report(format, plainroot_notifications_send_v2(&request, &id));
  if (result == CLI_EXIT_OK) {
    if (format == CLI_OUTPUT_JSON) printf("{\"id\":%" PRIu32 "}\n", id);
    else if (print_id) printf("%" PRIu32 "\n", id);
  }
  return result;
}
