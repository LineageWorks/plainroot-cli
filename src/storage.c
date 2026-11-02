#include "cli.h"
#include "commands.h"
#include "json_output.h"

#include <plainroot/storage/client.h>

#include <glib.h>

#include <errno.h>
#include <inttypes.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  STORAGE_SNAPSHOT_TIMEOUT_MS = 15000,
  STORAGE_OPERATION_TIMEOUT_MS = 120000,
};

typedef struct {
  uint64_t request_id;
  bool request_completed;
  plainroot_storage_result_v1 request_result;
  char *operation_id;
  uint32_t operation_state;
  uint32_t operation_error;
  bool have_operation_state;
  bool received_status;
} operation_capture;

static char *bytes_to_hex(plainroot_storage_bytes_v1 bytes) {
  static const char digits[] = "0123456789abcdef";
  if (bytes.size > 256 || (bytes.size != 0 && bytes.data == NULL)) return NULL;
  char *text = malloc(bytes.size * 2 + 1);
  if (text == NULL) return NULL;
  for (size_t index = 0; index < bytes.size; index++) {
    const unsigned char value = (unsigned char)bytes.data[index];
    text[index * 2] = digits[value >> 4];
    text[index * 2 + 1] = digits[value & 0x0f];
  }
  text[bytes.size * 2] = '\0';
  return text;
}

static int hex_digit(char value) {
  if (value >= '0' && value <= '9') return value - '0';
  if (value >= 'a' && value <= 'f') return value - 'a' + 10;
  if (value >= 'A' && value <= 'F') return value - 'A' + 10;
  return -1;
}

static bool hex_to_bytes(const char *text, char **data, size_t *size) {
  const size_t length = strlen(text);
  if (length == 0 || length > 512 || (length % 2) != 0) return false;
  char *decoded = malloc(length / 2);
  if (decoded == NULL) return false;
  for (size_t index = 0; index < length; index += 2) {
    const int high = hex_digit(text[index]);
    const int low = hex_digit(text[index + 1]);
    if (high < 0 || low < 0) {
      free(decoded);
      return false;
    }
    decoded[index / 2] = (char)((high << 4) | low);
  }
  *data = decoded;
  *size = length / 2;
  return true;
}

static int report_storage_result(cli_output_format format,
                                 plainroot_storage_result_v1 result) {
  switch (result) {
    case PLAINROOT_STORAGE_OK:
      return CLI_EXIT_OK;
    case PLAINROOT_STORAGE_INVALID_ARGUMENT:
      return cli_print_error(format, CLI_EXIT_USAGE, "invalid_argument",
                             CLI_TR("Invalid storage command argument."));
    case PLAINROOT_STORAGE_NOT_READY:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "not_ready",
                             CLI_TR("Storage information is not ready yet."));
    case PLAINROOT_STORAGE_INCOMPLETE:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "incomplete_snapshot",
                             CLI_TR("Storage data is incomplete; no operation was started."));
    case PLAINROOT_STORAGE_STALE:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "stale_entity",
                             CLI_TR("The selected storage item changed; list storage and try again."));
    case PLAINROOT_STORAGE_BUSY:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "busy",
                             CLI_TR("The storage item is busy."));
    case PLAINROOT_STORAGE_NOT_FOUND:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "not_found",
                             CLI_TR("The storage item was not found."));
    case PLAINROOT_STORAGE_PERMISSION_DENIED:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "permission_denied",
                             CLI_TR("Permission was denied."));
    case PLAINROOT_STORAGE_IO_ERROR:
      return cli_print_error(format, CLI_EXIT_SERVICE_UNAVAILABLE,
                             "service_unavailable",
                             CLI_TR("The storage service is unavailable."));
    default:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "storage_failure",
                             CLI_TR("The storage operation failed."));
  }
}

static int report_operation_outcome_unknown(
    cli_output_format format, const operation_capture *capture) {
  const char *message =
      CLI_TR("The operation outcome is unknown; refresh storage before retrying.");
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"error\":{\"code\":", stderr);
    cli_write_json_string(stderr, "outcome_unknown");
    fputs(",\"message\":", stderr);
    cli_write_json_string(stderr, message);
    if (capture->operation_id != NULL) {
      fputs(",\"operation_id\":", stderr);
      cli_write_json_string(stderr, capture->operation_id);
    }
    fputs("}}\n", stderr);
  } else {
    fprintf(stderr, "plainroot-ctl: %s\n", message);
    if (capture->operation_id != NULL)
      fprintf(stderr, "%s: %s\n", CLI_TR("Operation ID"),
              capture->operation_id);
  }
  return CLI_EXIT_OPERATION_FAILED;
}

static int wait_readable(int fd, int timeout_ms) {
  struct pollfd descriptor = {.fd = fd, .events = POLLIN};
  int result;
  do {
    result = poll(&descriptor, 1, timeout_ms);
  } while (result < 0 && errno == EINTR);
  return result;
}

static int64_t monotonic_milliseconds(void) {
  return g_get_monotonic_time() / 1000;
}

static plainroot_storage_result_v1 dispatch_client(
    plainroot_storage_client *client,
    plainroot_storage_client_snapshot_callback_v1 callback, void *user_data,
    plainroot_storage_error_v1 *error) {
  size_t dispatched = 0;
  return plainroot_storage_client_dispatch_v1(client, callback, user_data,
                                               &dispatched, error);
}

static plainroot_storage_result_v1 wait_initial_snapshot(
    plainroot_storage_client *client,
    plainroot_storage_client_snapshot **snapshot,
    plainroot_storage_error_v1 *error) {
  const int fd = plainroot_storage_client_notification_fd_v1(client);
  const int64_t deadline = monotonic_milliseconds() +
                           STORAGE_SNAPSHOT_TIMEOUT_MS;
  int retry_delay_ms = 100;
  int64_t retry_at = monotonic_milliseconds() + retry_delay_ms;
  for (;;) {
    plainroot_storage_result_v1 result =
        plainroot_storage_client_get_snapshot_v1(client, snapshot, error);
    if (result != PLAINROOT_STORAGE_NOT_READY) return result;
    int64_t now = monotonic_milliseconds();
    if (now >= retry_at) {
      result = plainroot_storage_client_request_snapshot_v1(client, error);
      if (result != PLAINROOT_STORAGE_OK) return result;
      retry_at = now + retry_delay_ms;
      retry_delay_ms = retry_delay_ms < 1000 ? retry_delay_ms * 2 : 1000;
      continue;
    }
    const int64_t remaining = deadline - now;
    if (remaining <= 0) return PLAINROOT_STORAGE_NOT_READY;
    const int64_t retry_in = retry_at - now;
    const int timeout_ms = (int)(remaining < retry_in ? remaining : retry_in);
    const int ready = wait_readable(fd, timeout_ms);
    if (ready == 0) continue;
    if (ready < 0) return PLAINROOT_STORAGE_IO_ERROR;
    result = dispatch_client(client, NULL, NULL, error);
    if (result == PLAINROOT_STORAGE_NOT_READY) {
      now = monotonic_milliseconds();
      retry_at = now + retry_delay_ms;
      retry_delay_ms = retry_delay_ms < 1000 ? retry_delay_ms * 2 : 1000;
      continue;
    }
    if (result != PLAINROOT_STORAGE_OK) return result;
  }
}

static bool bytes_equal(plainroot_storage_bytes_v1 left,
                        plainroot_storage_bytes_v1 right) {
  return left.size == right.size &&
         (left.size == 0 || memcmp(left.data, right.data, left.size) == 0);
}

static char *display_bytes(plainroot_storage_bytes_v1 bytes) {
  if (bytes.size == 0 || bytes.data == NULL) return g_strdup("");
  if (bytes.size > (size_t)G_MAXSSIZE) return g_strdup("");
  return g_utf8_make_valid(bytes.data, (gssize)bytes.size);
}

static bool get_block_device_for_volume(
    const plainroot_storage_client_snapshot *snapshot,
    const plainroot_storage_volume_v1 *volume,
    plainroot_storage_block_device_v1 *output) {
  const size_t count =
      plainroot_storage_client_snapshot_block_device_count_v1(snapshot);
  for (size_t index = 0; index < count; index++) {
    plainroot_storage_block_device_v1 candidate = {0};
    candidate.struct_size = sizeof(candidate);
    if (plainroot_storage_client_snapshot_get_block_device_v1(
            snapshot, index, &candidate) == PLAINROOT_STORAGE_OK &&
        bytes_equal(candidate.id, volume->block_device_id)) {
      *output = candidate;
      return true;
    }
  }
  return false;
}

static void write_json_string_field(const char *key,
                                    plainroot_storage_bytes_v1 value) {
  fputc('"', stdout);
  fputs(key, stdout);
  fputs("\":", stdout);
  char *valid = display_bytes(value);
  cli_write_json_string(stdout, valid == NULL ? "" : valid);
  g_free(valid);
}

static void print_storage_snapshot(
    const plainroot_storage_client_snapshot *snapshot,
    cli_output_format format) {
  plainroot_storage_snapshot_info_v1 info = {0};
  info.struct_size = sizeof(info);
  (void)plainroot_storage_client_snapshot_get_info_v1(snapshot, &info);
  const bool partial =
      (info.flags & PLAINROOT_STORAGE_SNAPSHOT_PARTIAL) != 0;
  const size_t volume_count =
      plainroot_storage_client_snapshot_volume_count_v1(snapshot);
  const size_t mount_count =
      plainroot_storage_client_snapshot_mount_count_v1(snapshot);

  if (format == CLI_OUTPUT_JSON) {
    printf("{\"schema_version\":1,\"revision\":%" PRIu64
           ",\"partial\":%s,\"volumes\":[",
           info.revision, partial ? "true" : "false");
    bool first_volume = true;
    for (size_t index = 0; index < volume_count; index++) {
      plainroot_storage_volume_v1 volume = {0};
      plainroot_storage_block_device_v1 block = {0};
      volume.struct_size = sizeof(volume);
      block.struct_size = sizeof(block);
      if (plainroot_storage_client_snapshot_get_volume_v1(
              snapshot, index, &volume) != PLAINROOT_STORAGE_OK)
        continue;
      const bool have_block =
          get_block_device_for_volume(snapshot, &volume, &block);
      char *id = bytes_to_hex(volume.id);
      char *block_id = bytes_to_hex(volume.block_device_id);
      if (!first_volume) fputc(',', stdout);
      first_volume = false;
      fputs("{\"id\":", stdout);
      cli_write_json_string(stdout, id == NULL ? "" : id);
      fputs(",\"block_device_id\":", stdout);
      cli_write_json_string(stdout, block_id == NULL ? "" : block_id);
      fputs(",", stdout);
      write_json_string_field("label", volume.label);
      fputs(",", stdout);
      write_json_string_field("filesystem", volume.filesystem_type);
      fputs(",\"device_node\":", stdout);
      char *node = have_block ? display_bytes(block.device_node) : g_strdup("");
      cli_write_json_string(stdout, node == NULL ? "" : node);
      printf(",\"mounted\":%s,\"read_only\":%s}",
             (volume.flags & PLAINROOT_STORAGE_VOLUME_MOUNTED) ? "true"
                                                               : "false",
             (volume.flags & PLAINROOT_STORAGE_VOLUME_READ_ONLY) ? "true"
                                                                  : "false");
      free(id);
      free(block_id);
      g_free(node);
    }
    fputs("],\"mounts\":[", stdout);
    bool first_mount = true;
    for (size_t index = 0; index < mount_count; index++) {
      plainroot_storage_mount_v1 mount = {0};
      mount.struct_size = sizeof(mount);
      if (plainroot_storage_client_snapshot_get_mount_v1(
              snapshot, index, &mount) != PLAINROOT_STORAGE_OK)
        continue;
      char *id = bytes_to_hex(mount.id);
      if (!first_mount) fputc(',', stdout);
      first_mount = false;
      fputs("{\"id\":", stdout);
      cli_write_json_string(stdout, id == NULL ? "" : id);
      fputs(",", stdout);
      write_json_string_field("target", mount.target);
      fputs(",", stdout);
      write_json_string_field("filesystem", mount.filesystem_type);
      printf(",\"read_only\":%s,\"network\":%s}",
             (mount.flags & PLAINROOT_STORAGE_MOUNT_READ_ONLY) ? "true"
                                                               : "false",
             (mount.flags & PLAINROOT_STORAGE_MOUNT_NETWORK) ? "true"
                                                              : "false");
      free(id);
    }
    fputs("]}\n", stdout);
    return;
  }

  printf("%s: %" PRIu64 " (%s)\n", CLI_TR("Storage revision"),
         info.revision, partial ? CLI_TR("partial") : CLI_TR("complete"));
  printf("%s (%zu):\n", CLI_TR("Volumes"), volume_count);
  for (size_t index = 0; index < volume_count; index++) {
    plainroot_storage_volume_v1 volume = {0};
    plainroot_storage_block_device_v1 block = {0};
    volume.struct_size = sizeof(volume);
    block.struct_size = sizeof(block);
    if (plainroot_storage_client_snapshot_get_volume_v1(
            snapshot, index, &volume) != PLAINROOT_STORAGE_OK)
      continue;
    const bool have_block = get_block_device_for_volume(snapshot, &volume, &block);
    char *id = bytes_to_hex(volume.id);
    char *label = display_bytes(volume.label);
    char *filesystem = display_bytes(volume.filesystem_type);
    char *node = have_block ? display_bytes(block.device_node) : g_strdup("");
    printf("  %s  %s  %s  %s%s%s  id=%s\n",
           label != NULL && label[0] != '\0' ? label : CLI_TR("Unnamed volume"),
           filesystem == NULL ? "" : filesystem,
           node == NULL ? "" : node,
           (volume.flags & PLAINROOT_STORAGE_VOLUME_MOUNTED)
               ? CLI_TR("mounted") : CLI_TR("not mounted"),
           (volume.flags & PLAINROOT_STORAGE_VOLUME_READ_ONLY)
               ? ", " : "",
           (volume.flags & PLAINROOT_STORAGE_VOLUME_READ_ONLY)
               ? CLI_TR("read-only") : "",
           id == NULL ? "" : id);
    free(id);
    g_free(label);
    g_free(filesystem);
    g_free(node);
  }
  printf("%s (%zu):\n", CLI_TR("Mounts"), mount_count);
  for (size_t index = 0; index < mount_count; index++) {
    plainroot_storage_mount_v1 mount = {0};
    mount.struct_size = sizeof(mount);
    if (plainroot_storage_client_snapshot_get_mount_v1(
            snapshot, index, &mount) != PLAINROOT_STORAGE_OK)
      continue;
    char *id = bytes_to_hex(mount.id);
    char *target = display_bytes(mount.target);
    char *filesystem = display_bytes(mount.filesystem_type);
    printf("  %s  %s%s%s%s  id=%s\n",
           target == NULL ? "" : target,
           filesystem == NULL ? "" : filesystem,
           (mount.flags & PLAINROOT_STORAGE_MOUNT_NETWORK)
               ? ", " : "",
           (mount.flags & PLAINROOT_STORAGE_MOUNT_NETWORK)
               ? CLI_TR("network") : "",
           (mount.flags & PLAINROOT_STORAGE_MOUNT_READ_ONLY)
               ? ", read-only" : "",
           id == NULL ? "" : id);
    free(id);
    g_free(target);
    g_free(filesystem);
  }
  if (partial)
    fprintf(stderr, "%s\n", CLI_TR("Warning: this snapshot is partial; storage operations are disabled."));
}

static void operation_event(const plainroot_storage_client_operation_event_v1 *event,
                            void *user_data) {
  operation_capture *capture = user_data;
  if (event->type == PLAINROOT_STORAGE_CLIENT_OPERATION_REQUEST_COMPLETED &&
      event->request_id == capture->request_id) {
    capture->request_completed = true;
    capture->request_result = event->result;
    if (event->operation_id.size != 0) {
      char *id = bytes_to_hex(event->operation_id);
      if (id != NULL) {
        if (capture->operation_id == NULL)
          capture->operation_id = id;
        else {
          if (strcmp(capture->operation_id, id) == 0 &&
              !capture->received_status) {
            capture->operation_state = event->operation_state;
            capture->operation_error = event->operation_error;
            capture->have_operation_state = true;
          }
          free(id);
        }
      }
    }
    if (capture->operation_id != NULL && !capture->received_status) {
      capture->operation_state = event->operation_state;
      capture->operation_error = event->operation_error;
      capture->have_operation_state = true;
    }
    return;
  }
  if (event->type != PLAINROOT_STORAGE_CLIENT_OPERATION_STATUS_CHANGED ||
      event->operation_id.size == 0)
    return;
  char *id = bytes_to_hex(event->operation_id);
  if (id == NULL) return;
  if (capture->operation_id == NULL) {
    capture->operation_id = id;
  } else if (strcmp(capture->operation_id, id) != 0) {
    free(id);
    return;
  } else {
    free(id);
  }
  capture->operation_state = event->operation_state;
  capture->operation_error = event->operation_error;
  capture->have_operation_state = true;
  capture->received_status = true;
}

static bool terminal_state(uint32_t state) {
  return state == PLAINROOT_STORAGE_OPERATION_SUCCEEDED ||
         state == PLAINROOT_STORAGE_OPERATION_FAILED ||
         state == PLAINROOT_STORAGE_OPERATION_CANCELLED ||
         state == PLAINROOT_STORAGE_OPERATION_INDETERMINATE;
}

static const char *operation_state_name(uint32_t state) {
  switch (state) {
    case PLAINROOT_STORAGE_OPERATION_ACCEPTED: return "accepted";
    case PLAINROOT_STORAGE_OPERATION_AUTHORIZING: return "authorizing";
    case PLAINROOT_STORAGE_OPERATION_REFRESHING_SNAPSHOT: return "refreshing_snapshot";
    case PLAINROOT_STORAGE_OPERATION_VALIDATING: return "validating";
    case PLAINROOT_STORAGE_OPERATION_STARTING_UNIT: return "starting_unit";
    case PLAINROOT_STORAGE_OPERATION_AWAITING_JOB: return "awaiting_job";
    case PLAINROOT_STORAGE_OPERATION_RECONCILING: return "reconciling";
    case PLAINROOT_STORAGE_OPERATION_SUCCEEDED: return "succeeded";
    case PLAINROOT_STORAGE_OPERATION_FAILED: return "failed";
    case PLAINROOT_STORAGE_OPERATION_CANCELLED: return "cancelled";
    case PLAINROOT_STORAGE_OPERATION_INDETERMINATE: return "indeterminate";
    default: return "unknown";
  }
}

static int report_operation_error(cli_output_format format, uint32_t error) {
  switch (error) {
    case PLAINROOT_STORAGE_OPERATION_ERROR_AUTHORIZATION_DENIED:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "permission_denied", CLI_TR("Permission was denied."));
    case PLAINROOT_STORAGE_OPERATION_ERROR_INCOMPLETE_SNAPSHOT:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "incomplete_snapshot", CLI_TR("Storage data is incomplete; no operation was started."));
    case PLAINROOT_STORAGE_OPERATION_ERROR_STALE_ENTITY:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "stale_entity", CLI_TR("The selected storage item changed; list storage and try again."));
    case PLAINROOT_STORAGE_OPERATION_ERROR_UNSUPPORTED_FILESYSTEM:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "unsupported_filesystem", CLI_TR("This filesystem is not supported for mounting."));
    case PLAINROOT_STORAGE_OPERATION_ERROR_ALREADY_MOUNTED:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "already_mounted", CLI_TR("The volume is already mounted."));
    case PLAINROOT_STORAGE_OPERATION_ERROR_MOUNT_NOT_OWNED:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "not_owned", CLI_TR("This mount is not managed by Plainroot."));
    case PLAINROOT_STORAGE_OPERATION_ERROR_BUSY:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "busy",
                             CLI_TR("The storage item is busy."));
    case PLAINROOT_STORAGE_OPERATION_ERROR_AUTHORIZATION_UNAVAILABLE:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "authorization_unavailable", CLI_TR("The authorization service is unavailable."));
    case PLAINROOT_STORAGE_OPERATION_ERROR_CATALOG_FAILED:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "storage_failure", CLI_TR("The storage catalog failed."));
    case PLAINROOT_STORAGE_OPERATION_ERROR_OUTCOME_UNKNOWN:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "outcome_unknown", CLI_TR("The operation outcome is unknown; refresh storage before retrying."));
    case PLAINROOT_STORAGE_OPERATION_ERROR_MOUNTPOINT_UNAVAILABLE:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "mountpoint_unavailable", CLI_TR("A mount location could not be created."));
    default:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "operation_failed", CLI_TR("The storage operation failed."));
  }
}

static void print_operation_result(cli_output_format format, const char *action,
                                   const operation_capture *capture) {
  const char *state = operation_state_name(capture->operation_state);
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"operation\":", stdout);
    cli_write_json_string(stdout, action);
    fputs(",\"operation_id\":", stdout);
    cli_write_json_string(stdout, capture->operation_id == NULL
                                     ? "" : capture->operation_id);
    fputs(",\"state\":", stdout);
    cli_write_json_string(stdout, state);
    fputs("}\n", stdout);
    return;
  }
  printf("%s\n", CLI_TR("Storage operation completed successfully."));
  printf("%s: %s\n", CLI_TR("Operation ID"),
         capture->operation_id == NULL ? "" : capture->operation_id);
}

static int run_storage_operation(plainroot_storage_client *client,
                                 const char *action, const char *entity_id,
                                 bool read_only,
                                 cli_output_format format) {
  char *entity_bytes = NULL;
  size_t entity_size = 0;
  if (!hex_to_bytes(entity_id, &entity_bytes, &entity_size))
    return cli_print_error(format, CLI_EXIT_USAGE, "invalid_argument",
                           CLI_TR("Storage IDs must be hexadecimal values printed by storage list."));

  plainroot_storage_error_v1 error = {0};
  error.struct_size = sizeof(error);
  plainroot_storage_client_snapshot *snapshot = NULL;
  plainroot_storage_result_v1 result =
      wait_initial_snapshot(client, &snapshot, &error);
  if (result != PLAINROOT_STORAGE_OK) {
    free(entity_bytes);
    return report_storage_result(format, result);
  }
  plainroot_storage_snapshot_info_v1 info = {0};
  info.struct_size = sizeof(info);
  (void)plainroot_storage_client_snapshot_get_info_v1(snapshot, &info);
  if ((info.flags & PLAINROOT_STORAGE_SNAPSHOT_PARTIAL) != 0) {
    plainroot_storage_client_snapshot_release_v1(snapshot);
    free(entity_bytes);
    return report_storage_result(format, PLAINROOT_STORAGE_INCOMPLETE);
  }

  const plainroot_storage_bytes_v1 id = {entity_bytes, entity_size};
  bool exists = false;
  if (strcmp(action, "mount") == 0) {
    const size_t count =
        plainroot_storage_client_snapshot_volume_count_v1(snapshot);
    for (size_t index = 0; index < count; index++) {
      plainroot_storage_volume_v1 volume = {0};
      volume.struct_size = sizeof(volume);
      if (plainroot_storage_client_snapshot_get_volume_v1(
              snapshot, index, &volume) == PLAINROOT_STORAGE_OK &&
          bytes_equal(volume.id, id)) {
        exists = true;
        break;
      }
    }
  } else {
    const size_t count =
        plainroot_storage_client_snapshot_mount_count_v1(snapshot);
    for (size_t index = 0; index < count; index++) {
      plainroot_storage_mount_v1 mount = {0};
      mount.struct_size = sizeof(mount);
      if (plainroot_storage_client_snapshot_get_mount_v1(
              snapshot, index, &mount) == PLAINROOT_STORAGE_OK &&
          bytes_equal(mount.id, id)) {
        exists = true;
        break;
      }
    }
  }
  plainroot_storage_client_snapshot_release_v1(snapshot);
  if (!exists) {
    free(entity_bytes);
    return report_storage_result(format, PLAINROOT_STORAGE_NOT_FOUND);
  }

  operation_capture capture = {0};
  capture.request_result = PLAINROOT_STORAGE_OK;
  result = plainroot_storage_client_set_operation_callback_v1(
      client, operation_event, &capture, &error);
  if (result != PLAINROOT_STORAGE_OK) {
    free(entity_bytes);
    return report_storage_result(format, result);
  }
  if (strcmp(action, "mount") == 0) {
    result = plainroot_storage_client_mount_volume_v1(
        client, id, read_only ? 1 : 0, &capture.request_id, &error);
  } else {
    result = plainroot_storage_client_unmount_mount_v1(
        client, id, &capture.request_id, &error);
  }
  free(entity_bytes);
  if (result != PLAINROOT_STORAGE_OK)
    return report_storage_result(format, result);

  const int fd = plainroot_storage_client_notification_fd_v1(client);
  bool failed = false;
  result = PLAINROOT_STORAGE_OK;
  const int64_t deadline = monotonic_milliseconds() +
                           STORAGE_OPERATION_TIMEOUT_MS;
  for (;;) {
    if (capture.request_completed &&
        capture.request_result != PLAINROOT_STORAGE_OK) {
      result = capture.request_result;
      failed = true;
      break;
    }
    if (capture.request_completed && capture.have_operation_state &&
        terminal_state(capture.operation_state))
      break;
    const int64_t remaining = deadline - monotonic_milliseconds();
    if (remaining <= 0) {
      result = PLAINROOT_STORAGE_NOT_READY;
      failed = true;
      break;
    }
    const int ready = wait_readable(
        fd, remaining > STORAGE_OPERATION_TIMEOUT_MS
                ? STORAGE_OPERATION_TIMEOUT_MS : (int)remaining);
    if (ready == 0) {
      result = PLAINROOT_STORAGE_NOT_READY;
      failed = true;
      break;
    }
    if (ready < 0) {
      result = PLAINROOT_STORAGE_IO_ERROR;
      failed = true;
      break;
    }
    result = dispatch_client(client, NULL, NULL, &error);
    if (result != PLAINROOT_STORAGE_OK) {
      failed = true;
      break;
    }
  }
  if (!failed && (!capture.request_completed || !capture.have_operation_state ||
                  !terminal_state(capture.operation_state))) {
    result = PLAINROOT_STORAGE_NOT_READY;
    failed = true;
  }
  if (!failed && capture.operation_state != PLAINROOT_STORAGE_OPERATION_SUCCEEDED) {
    const uint32_t operation_error = capture.operation_error;
    free(capture.operation_id);
    return report_operation_error(format, operation_error);
  }
  if (failed) {
    const bool request_failed = capture.request_completed &&
                                capture.request_result != PLAINROOT_STORAGE_OK;
    if (!request_failed) {
      const int exit_code = report_operation_outcome_unknown(format, &capture);
      free(capture.operation_id);
      return exit_code;
    }
    free(capture.operation_id);
    return report_storage_result(format, result);
  }
  print_operation_result(format, action, &capture);
  free(capture.operation_id);
  return CLI_EXIT_OK;
}

int cli_run_storage(cli_command_action action, int argc, char *const argv[],
                    cli_output_format format) {
  plainroot_storage_client *client = NULL;
  plainroot_storage_error_v1 error = {0};
  error.struct_size = sizeof(error);
  plainroot_storage_result_v1 result =
      plainroot_storage_client_create_v1(NULL, &client, &error);
  if (result != PLAINROOT_STORAGE_OK || client == NULL)
    return report_storage_result(format, result);

  int exit_code = CLI_EXIT_OPERATION_FAILED;
  if (action == CLI_COMMAND_STORAGE_LIST) {
    plainroot_storage_client_snapshot *snapshot = NULL;
    result = wait_initial_snapshot(client, &snapshot, &error);
    if (result == PLAINROOT_STORAGE_OK) {
      print_storage_snapshot(snapshot, format);
      plainroot_storage_client_snapshot_release_v1(snapshot);
      exit_code = CLI_EXIT_OK;
    } else {
      exit_code = report_storage_result(format, result);
    }
  } else {
    const char *entity_id = "";
    bool read_only = false;
    for (int index = 0; index < argc; index++) {
      if (strcmp(argv[index], "--read-only") == 0 ||
          strcmp(argv[index], "--yes") == 0) {
        if (strcmp(argv[index], "--read-only") == 0) read_only = true;
        continue;
      }
      entity_id = argv[index];
    }
    const char *operation = action == CLI_COMMAND_STORAGE_MOUNT
                                ? "mount" : "unmount";
    exit_code = run_storage_operation(client, operation, entity_id,
                                      read_only, format);
  }
  plainroot_storage_client_destroy_v1(client);
  return exit_code;
}
