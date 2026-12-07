#define _POSIX_C_SOURCE 200809L

#include "cli.h"
#include "commands.h"
#include "json_output.h"

#include <plainroot/storage/network_client.h>

#include <glib.h>

#include <errno.h>
#include <inttypes.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum {
  NETWORK_SNAPSHOT_TIMEOUT_MS = 15000,
  NETWORK_OPERATION_TIMEOUT_MS = 120000,
  NETWORK_OPERATION_POLL_MS = 1000,
};

typedef struct {
  uint64_t waiting_for_request;
  bool request_completed;
  plainroot_storage_result_v1 request_result;
  char *request_operation_id;
  char *latest_operation_id;
  char *mount_id;
  char *mount_path;
  uint32_t operation_kind;
  uint32_t operation_state;
  uint32_t operation_error;
  bool have_operation_state;
  plainroot_storage_result_v1 service_error;
  bool have_service_error;
} network_capture;

static int64_t monotonic_milliseconds(void) {
  struct timespec now = {0};
  if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0;
  return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static int wait_readable(int fd, int timeout_ms) {
  struct pollfd descriptor = {.fd = fd, .events = POLLIN};
  int result;
  do {
    result = poll(&descriptor, 1, timeout_ms);
  } while (result < 0 && errno == EINTR);
  return result;
}

static char *copy_bytes(plainroot_storage_bytes_v1 bytes) {
  if (bytes.size == 0 || bytes.data == NULL) return strdup("");
  if (bytes.size > 4096) return NULL;
  char *copy = malloc(bytes.size + 1);
  if (copy == NULL) return NULL;
  memcpy(copy, bytes.data, bytes.size);
  copy[bytes.size] = '\0';
  return copy;
}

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

static bool hex_to_bytes(const char *text, char **output, size_t *size) {
  const size_t length = strlen(text);
  if (length == 0 || length > 512 || (length % 2) != 0) return false;
  char *data = malloc(length / 2);
  if (data == NULL) return false;
  for (size_t index = 0; index < length; index += 2) {
    const int high = hex_digit(text[index]);
    const int low = hex_digit(text[index + 1]);
    if (high < 0 || low < 0) {
      free(data);
      return false;
    }
    data[index / 2] = (char)((high << 4) | low);
  }
  *output = data;
  *size = length / 2;
  return true;
}

static char *display_bytes(plainroot_storage_bytes_v1 bytes) {
  if (bytes.size == 0 || bytes.data == NULL) return strdup("");
  if (bytes.size > (size_t)G_MAXSSIZE) return strdup("");
  return g_utf8_make_valid(bytes.data, (gssize)bytes.size);
}

static void on_network_event(const plainroot_storage_network_event_v1 *event,
                            void *user_data) {
  network_capture *capture = user_data;
  if (event == NULL) return;
  if (event->type == PLAINROOT_STORAGE_NETWORK_EVENT_REQUEST_COMPLETED &&
      event->request_id == capture->waiting_for_request) {
    capture->request_completed = true;
    capture->request_result = event->result;
    free(capture->request_operation_id);
    capture->request_operation_id = copy_bytes(event->operation_id);
  }
  if (event->type == PLAINROOT_STORAGE_NETWORK_EVENT_ERROR) {
    capture->have_service_error = true;
    capture->service_error = event->result;
  }
  if (event->operation_id.size == 0) return;
  char *operation_id = copy_bytes(event->operation_id);
  if (operation_id == NULL) return;
  free(capture->latest_operation_id);
  capture->latest_operation_id = operation_id;
  free(capture->mount_id);
  capture->mount_id = copy_bytes(event->mount_id);
  free(capture->mount_path);
  capture->mount_path = copy_bytes(event->mount_path);
  capture->operation_kind = event->operation_kind;
  capture->operation_state = event->operation_state;
  capture->operation_error = event->operation_error;
  capture->have_operation_state = true;
}

static plainroot_storage_result_v1 dispatch_network(
    plainroot_storage_network_client *client, network_capture *capture) {
  size_t dispatched = 0;
  plainroot_storage_error_v1 error = {.struct_size = sizeof(error)};
  return plainroot_storage_network_client_dispatch_v1(
      client, on_network_event, capture, &dispatched, &error);
}

static int report_network_result(cli_output_format format,
                                 plainroot_storage_result_v1 result) {
  switch (result) {
    case PLAINROOT_STORAGE_OK:
      return CLI_EXIT_OK;
    case PLAINROOT_STORAGE_INVALID_ARGUMENT:
      return cli_print_error(format, CLI_EXIT_USAGE, "invalid_argument",
                             CLI_TR("Invalid network command argument."));
    case PLAINROOT_STORAGE_NOT_SUPPORTED:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "dependency_unavailable",
                             CLI_TR("SFTP mounting requires sshfs and fusermount3."));
    case PLAINROOT_STORAGE_PERMISSION_DENIED:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "permission_denied",
                             CLI_TR("Permission was denied."));
    case PLAINROOT_STORAGE_NOT_READY:
    case PLAINROOT_STORAGE_IO_ERROR:
      return cli_print_error(format, CLI_EXIT_SERVICE_UNAVAILABLE,
                             "service_unavailable",
                             CLI_TR("The network service is unavailable."));
    case PLAINROOT_STORAGE_NOT_FOUND:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "not_found",
                             CLI_TR("The network mount or operation was not found."));
    case PLAINROOT_STORAGE_OUT_OF_MEMORY:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "resource_exhausted",
                             CLI_TR("The network request could not be allocated."));
    default:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED,
                             "network_failure",
                             CLI_TR("The network operation failed."));
  }
}

static bool operation_is_terminal(uint32_t state) {
  return state == PLAINROOT_STORAGE_NETWORK_OPERATION_SUCCEEDED ||
         state == PLAINROOT_STORAGE_NETWORK_OPERATION_FAILED ||
         state == PLAINROOT_STORAGE_NETWORK_OPERATION_CANCELLED ||
         state == PLAINROOT_STORAGE_NETWORK_OPERATION_INDETERMINATE;
}

static const char *operation_state_name(uint32_t state) {
  switch (state) {
    case PLAINROOT_STORAGE_NETWORK_OPERATION_ACCEPTED: return "accepted";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_CONNECTING: return "connecting";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_UNMOUNTING: return "unmounting";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_STOPPING: return "stopping";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_SUCCEEDED: return "succeeded";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_FAILED: return "failed";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_CANCELLED: return "cancelled";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_INDETERMINATE: return "indeterminate";
    default: return "unknown";
  }
}

static const char *operation_error_name(uint32_t error) {
  switch (error) {
    case PLAINROOT_STORAGE_NETWORK_OPERATION_ERROR_NONE: return "none";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_ERROR_INVALID_REQUEST: return "invalid_request";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_ERROR_DEPENDENCY_UNAVAILABLE: return "dependency_unavailable";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_ERROR_MOUNTPOINT_UNAVAILABLE: return "mountpoint_unavailable";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_ERROR_SYSTEMD_FAILED: return "systemd_failed";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_ERROR_CONNECTION_FAILED: return "connection_failed";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_ERROR_UNMOUNT_FAILED: return "unmount_failed";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_ERROR_CANCELLED: return "cancelled";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_ERROR_OUTCOME_UNKNOWN: return "outcome_unknown";
    case PLAINROOT_STORAGE_NETWORK_OPERATION_ERROR_MOUNT_FAILED: return "mount_failed";
    default: return "unknown";
  }
}

static void print_network_mounts(
    const plainroot_storage_network_mount_snapshot *snapshot,
    cli_output_format format) {
  const size_t count =
      plainroot_storage_network_mount_snapshot_count_v1(snapshot);
  const uint64_t revision =
      plainroot_storage_network_mount_snapshot_revision_v1(snapshot);
  if (format == CLI_OUTPUT_JSON) {
    printf("{\"schema_version\":1,\"revision\":%" PRIu64
           ",\"mounts\":[", revision);
  } else {
    printf("%s: %" PRIu64 "\n", CLI_TR("Network mounts revision"), revision);
    if (count == 0) printf("%s\n", CLI_TR("No managed network mounts."));
  }
  size_t emitted = 0;
  for (size_t index = 0; index < count; index++) {
    plainroot_storage_network_mount_v1 mount = {
        .struct_size = sizeof(mount),
    };
    if (plainroot_storage_network_mount_snapshot_get_v1(snapshot, index,
                                                         &mount) !=
        PLAINROOT_STORAGE_OK)
      continue;
    char *id = bytes_to_hex(mount.id);
    char *path = display_bytes(mount.path);
    char *host = display_bytes(mount.host);
    char *username = display_bytes(mount.username);
    char *remote_path = display_bytes(mount.remote_path);
    if (format == CLI_OUTPUT_JSON) {
      if (emitted != 0) putchar(',');
      emitted++;
      fputs("{\"id\":", stdout);
      cli_write_json_string(stdout, id == NULL ? "" : id);
      fputs(",\"path\":", stdout);
      cli_write_json_string(stdout, path == NULL ? "" : path);
      fputs(",\"host\":", stdout);
      cli_write_json_string(stdout, host == NULL ? "" : host);
      fputs(",\"username\":", stdout);
      cli_write_json_string(stdout, username == NULL ? "" : username);
      fputs(",\"remote_path\":", stdout);
      cli_write_json_string(stdout, remote_path == NULL ? "" : remote_path);
      fputc('}', stdout);
    } else {
      printf("%s\t%s\t%s@%s:%s\n", id == NULL ? "" : id,
             path == NULL ? "" : path,
             username == NULL || username[0] == '\0' ? "<default>" : username,
             host == NULL ? "" : host,
             remote_path == NULL ? "" : remote_path);
    }
    free(id);
    g_free(path);
    g_free(host);
    g_free(username);
    g_free(remote_path);
  }
  if (format == CLI_OUTPUT_JSON) fputs("]}\n", stdout);
}

static int wait_for_snapshot(plainroot_storage_network_client *client,
                             network_capture *capture,
                             plainroot_storage_network_mount_snapshot **output) {
  const int fd = plainroot_storage_network_client_notification_fd_v1(client);
  const int64_t deadline = monotonic_milliseconds() +
                            NETWORK_SNAPSHOT_TIMEOUT_MS;
  int64_t request_at = monotonic_milliseconds();
  int backoff_ms = 100;
  for (;;) {
    plainroot_storage_error_v1 error = {.struct_size = sizeof(error)};
    plainroot_storage_result_v1 result =
        plainroot_storage_network_client_get_mounts_v1(client, output, &error);
    if (result != PLAINROOT_STORAGE_NOT_READY) return result;
    const int64_t now = monotonic_milliseconds();
    if (now >= deadline) return PLAINROOT_STORAGE_NOT_READY;
    if (now >= request_at) {
      uint64_t request_id = 0;
      result = plainroot_storage_network_client_request_mounts_v1(
          client, &request_id, &error);
      if (result != PLAINROOT_STORAGE_OK) return result;
      request_at = now + backoff_ms;
      if (backoff_ms < 1000) backoff_ms *= 2;
    }
    int timeout_ms = (int)(deadline - now);
    const int64_t retry_in = request_at - now;
    if (retry_in > 0 && retry_in < timeout_ms) timeout_ms = (int)retry_in;
    const int ready = wait_readable(fd, timeout_ms);
    if (ready < 0) return PLAINROOT_STORAGE_IO_ERROR;
    if (ready > 0) {
      result = dispatch_network(client, capture);
      if (result != PLAINROOT_STORAGE_OK) return result;
      if (capture->have_service_error) return capture->service_error;
    }
  }
}

static int wait_for_request(plainroot_storage_network_client *client,
                            network_capture *capture, uint64_t request_id,
                            int64_t deadline) {
  capture->waiting_for_request = request_id;
  capture->request_completed = false;
  capture->request_result = PLAINROOT_STORAGE_IO_ERROR;
  const int fd = plainroot_storage_network_client_notification_fd_v1(client);
  while (!capture->request_completed) {
    const int64_t now = monotonic_milliseconds();
    if (now >= deadline) return CLI_EXIT_OPERATION_FAILED;
    const int ready = wait_readable(fd, (int)(deadline - now));
    if (ready < 0) return CLI_EXIT_OPERATION_FAILED;
    if (ready == 0) continue;
    const plainroot_storage_result_v1 result =
        dispatch_network(client, capture);
    if (result != PLAINROOT_STORAGE_OK) {
      capture->service_error = result;
      capture->have_service_error = true;
      return CLI_EXIT_OPERATION_FAILED;
    }
    if (capture->have_service_error) return CLI_EXIT_OPERATION_FAILED;
  }
  return CLI_EXIT_OK;
}

static int report_unknown_operation(cli_output_format format,
                                    const char *operation_id) {
  const char *message =
      CLI_TR("The operation outcome is unknown; list network mounts before retrying.");
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"error\":{\"code\":", stderr);
    cli_write_json_string(stderr, "outcome_unknown");
    fputs(",\"message\":", stderr);
    cli_write_json_string(stderr, message);
    if (operation_id != NULL && operation_id[0] != '\0') {
      fputs(",\"operation_id\":", stderr);
      cli_write_json_string(stderr, operation_id);
    }
    fputs("}}\n", stderr);
  } else {
    fprintf(stderr, "plainroot-ctl: %s\n", message);
    if (operation_id != NULL && operation_id[0] != '\0')
      fprintf(stderr, "%s: %s\n", CLI_TR("Operation ID"), operation_id);
  }
  return CLI_EXIT_OPERATION_FAILED;
}

static int run_network_operation(
    plainroot_storage_network_client *client,
    plainroot_storage_network_request_kind_v1 request_kind,
    const char *host, const char *username, uint16_t port,
    const char *remote_path, plainroot_storage_bytes_v1 mount_id,
    cli_output_format format) {
  network_capture capture = {0};
  plainroot_storage_error_v1 error = {.struct_size = sizeof(error)};
  uint64_t request_id = 0;
  plainroot_storage_result_v1 result;
  if (request_kind == PLAINROOT_STORAGE_NETWORK_REQUEST_CONNECT) {
    result = plainroot_storage_network_client_connect_sftp_v1(
        client, host, username, port, remote_path, &request_id, &error);
  } else {
    result = plainroot_storage_network_client_disconnect_v1(
        client, mount_id, &request_id, &error);
  }
  if (result != PLAINROOT_STORAGE_OK) {
    free(capture.request_operation_id);
    free(capture.latest_operation_id);
    free(capture.mount_id);
    free(capture.mount_path);
    return report_network_result(format, result);
  }
  const int64_t deadline = monotonic_milliseconds() +
                           NETWORK_OPERATION_TIMEOUT_MS;
  int wait_result = wait_for_request(client, &capture, request_id, deadline);
  if (wait_result != CLI_EXIT_OK) {
    free(capture.request_operation_id);
    free(capture.latest_operation_id);
    free(capture.mount_id);
    free(capture.mount_path);
    return report_unknown_operation(format, NULL);
  }
  if (capture.request_result != PLAINROOT_STORAGE_OK) {
    result = capture.request_result;
    free(capture.request_operation_id);
    free(capture.latest_operation_id);
    free(capture.mount_id);
    free(capture.mount_path);
    return report_network_result(format, result);
  }
  if (capture.request_operation_id == NULL ||
      capture.request_operation_id[0] == '\0') {
    free(capture.request_operation_id);
    free(capture.latest_operation_id);
    free(capture.mount_id);
    free(capture.mount_path);
    return report_unknown_operation(format, NULL);
  }

  char *encoded_operation_id = bytes_to_hex(
      (plainroot_storage_bytes_v1){capture.request_operation_id,
                                  strlen(capture.request_operation_id)});
  char *encoded_mount_id = NULL;
  for (;;) {
    if (capture.have_operation_state && capture.latest_operation_id != NULL &&
        strcmp(capture.latest_operation_id,
               capture.request_operation_id) == 0 &&
        operation_is_terminal(capture.operation_state))
      break;
    if (monotonic_milliseconds() >= deadline) {
      free(encoded_mount_id);
      free(capture.request_operation_id);
      free(capture.latest_operation_id);
      free(capture.mount_id);
      free(capture.mount_path);
      const int exit_code =
          report_unknown_operation(format, encoded_operation_id);
      free(encoded_operation_id);
      return exit_code;
    }

    uint64_t query_id = 0;
    result = plainroot_storage_network_client_get_operation_v1(
        client,
        (plainroot_storage_bytes_v1){capture.request_operation_id,
                                    strlen(capture.request_operation_id)},
        &query_id, &error);
    if (result != PLAINROOT_STORAGE_OK) break;
    wait_result = wait_for_request(client, &capture, query_id, deadline);
    if (wait_result != CLI_EXIT_OK) break;
    if (capture.request_result != PLAINROOT_STORAGE_OK) {
      result = capture.request_result;
      break;
    }
    if (!capture.have_operation_state || capture.latest_operation_id == NULL ||
        strcmp(capture.latest_operation_id,
               capture.request_operation_id) != 0)
      break;
    if (operation_is_terminal(capture.operation_state)) break;
    const int ready = wait_readable(
        plainroot_storage_network_client_notification_fd_v1(client),
        NETWORK_OPERATION_POLL_MS);
    if (ready < 0) break;
    if (ready > 0) (void)dispatch_network(client, &capture);
  }

  if (!capture.have_operation_state || capture.latest_operation_id == NULL ||
      strcmp(capture.latest_operation_id, capture.request_operation_id) != 0 ||
      !operation_is_terminal(capture.operation_state)) {
    free(encoded_mount_id);
    free(capture.request_operation_id);
    free(capture.latest_operation_id);
    free(capture.mount_id);
    free(capture.mount_path);
    const int exit_code = report_unknown_operation(format, encoded_operation_id);
    free(encoded_operation_id);
    return exit_code;
  }
  if (capture.mount_id != NULL && capture.mount_id[0] != '\0')
    encoded_mount_id = bytes_to_hex((plainroot_storage_bytes_v1){
        capture.mount_id, strlen(capture.mount_id)});

  const bool succeeded = capture.operation_state ==
                         PLAINROOT_STORAGE_NETWORK_OPERATION_SUCCEEDED;
  if (format == CLI_OUTPUT_JSON) {
    printf("{\"schema_version\":1,\"operation\":\"%s\",\"operation_id\":",
           request_kind == PLAINROOT_STORAGE_NETWORK_REQUEST_CONNECT
               ? "connect_sftp" : "disconnect");
    cli_write_json_string(stdout, encoded_operation_id == NULL
                                     ? "" : encoded_operation_id);
    fputs(",\"state\":", stdout);
    cli_write_json_string(stdout,
                          operation_state_name(capture.operation_state));
    fputs(",\"error\":", stdout);
    cli_write_json_string(stdout,
                          operation_error_name(capture.operation_error));
    fputs(",\"mount_id\":", stdout);
    if (encoded_mount_id == NULL) fputs("null", stdout);
    else cli_write_json_string(stdout, encoded_mount_id);
    fputs(",\"mount_path\":", stdout);
    if (capture.mount_path == NULL || capture.mount_path[0] == '\0')
      fputs("null", stdout);
    else cli_write_json_string(stdout, capture.mount_path);
    fputs("}\n", stdout);
  } else if (succeeded) {
    printf("%s: %s\n", CLI_TR("Network operation"),
           CLI_TR(request_kind == PLAINROOT_STORAGE_NETWORK_REQUEST_CONNECT
                      ? "SFTP connected." : "Network mount disconnected."));
    if (capture.mount_path != NULL && capture.mount_path[0] != '\0')
      printf("%s: %s\n", CLI_TR("Mount path"), capture.mount_path);
  } else {
    fprintf(stderr, "plainroot-ctl: %s: %s\n",
            CLI_TR("Network operation failed"),
            operation_error_name(capture.operation_error));
  }

  free(encoded_operation_id);
  free(encoded_mount_id);
  free(capture.request_operation_id);
  free(capture.latest_operation_id);
  free(capture.mount_id);
  free(capture.mount_path);
  return succeeded ? CLI_EXIT_OK : CLI_EXIT_OPERATION_FAILED;
}

int cli_run_network(cli_command_action action, int argc, char *const argv[],
                    cli_output_format format) {
  plainroot_storage_network_client *client = NULL;
  plainroot_storage_error_v1 error = {.struct_size = sizeof(error)};
  plainroot_storage_result_v1 result =
      plainroot_storage_network_client_create_v1(&client, &error);
  if (result != PLAINROOT_STORAGE_OK || client == NULL)
    return report_network_result(format, result);

  network_capture capture = {0};
  int exit_code = CLI_EXIT_OPERATION_FAILED;
  if (action == CLI_COMMAND_NETWORK_LIST) {
    plainroot_storage_network_mount_snapshot *snapshot = NULL;
    result = wait_for_snapshot(client, &capture, &snapshot);
    if (result == PLAINROOT_STORAGE_OK) {
      print_network_mounts(snapshot, format);
      plainroot_storage_network_mount_snapshot_release_v1(snapshot);
      exit_code = CLI_EXIT_OK;
    } else {
      exit_code = report_network_result(format, result);
    }
  } else if (action == CLI_COMMAND_NETWORK_CONNECT_SFTP) {
    const char *host = argc > 0 ? argv[0] : "";
    const char *username = "";
    const char *remote_path = "/";
    uint16_t port = 22;
    for (int index = 1; index < argc; index++) {
      if (strcmp(argv[index], "--username") == 0 && index + 1 < argc)
        username = argv[++index];
      else if (strcmp(argv[index], "--remote-path") == 0 && index + 1 < argc)
        remote_path = argv[++index];
      else if (strcmp(argv[index], "--port") == 0 && index + 1 < argc) {
        const unsigned long parsed = strtoul(argv[++index], NULL, 10);
        port = (uint16_t)parsed;
      }
    }
    exit_code = run_network_operation(
        client, PLAINROOT_STORAGE_NETWORK_REQUEST_CONNECT, host, username,
        port, remote_path, (plainroot_storage_bytes_v1){0}, format);
  } else {
    const char *encoded_id = NULL;
    for (int index = 0; index < argc; index++) {
      if (strcmp(argv[index], "--yes") != 0) encoded_id = argv[index];
    }
    char *mount_id = NULL;
    size_t mount_id_size = 0;
    if (encoded_id == NULL ||
        !hex_to_bytes(encoded_id, &mount_id, &mount_id_size)) {
      exit_code = cli_print_error(format, CLI_EXIT_USAGE, "invalid_argument",
                                  CLI_TR("Invalid network mount ID."));
    } else {
      exit_code = run_network_operation(
          client, PLAINROOT_STORAGE_NETWORK_REQUEST_DISCONNECT, NULL, NULL,
          0, NULL, (plainroot_storage_bytes_v1){mount_id, mount_id_size},
          format);
    }
    free(mount_id);
  }
  plainroot_storage_network_client_destroy_v1(client);
  free(capture.request_operation_id);
  free(capture.latest_operation_id);
  free(capture.mount_id);
  free(capture.mount_path);
  return exit_code;
}
