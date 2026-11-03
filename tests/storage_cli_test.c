#define _POSIX_C_SOURCE 200809L

#include <plainroot/storage/client.h>

#include <systemd/sd-bus-vtable.h>
#include <systemd/sd-bus.h>

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static const char k_bus_name[] = "org.plainroot.Storaged";
static const char k_object_path[] = "/org/plainroot/Storaged";
static const char k_interface[] = "org.plainroot.Storaged1";
static const char k_volume_id[] = "volume-1";
static const char k_mount_id[] = "mount-1";

typedef struct MockService {
  sd_bus *bus;
  sd_bus_slot *slot;
  char destination[128];
  char operation_id[32];
  char operation_object_id[32];
  uint32_t operation_kind;
  unsigned int mount_calls;
  unsigned int unmount_calls;
  bool last_mount_read_only;
  bool terminal_pending;
  bool terminal_sent;
  int64_t terminal_deadline_ms;
} MockService;

static bool require(bool condition, const char *message) {
  if (condition) return true;
  fprintf(stderr, "FAIL: %s\n", message);
  return false;
}

static int64_t monotonic_milliseconds(void) {
  struct timespec now;
  if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0;
  return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static bool append_bytes(sd_bus_message *message, const char *value,
                         size_t size) {
  return sd_bus_message_append_array(message, SD_BUS_TYPE_BYTE, value, size) >=
         0;
}

static bool append_empty_array(sd_bus_message *message,
                               const char *element_signature) {
  return sd_bus_message_open_container(message, SD_BUS_TYPE_ARRAY,
                                       element_signature) >= 0 &&
         sd_bus_message_close_container(message) >= 0;
}

static bool append_single_record(sd_bus_message *message,
                                 const char *record_signature,
                                 bool is_volume) {
  const char *element_signature = is_volume
      ? "(ayayayayayu)" : "(ayayayayttuuu)";
  if (sd_bus_message_open_container(message, SD_BUS_TYPE_ARRAY,
                                    element_signature) < 0 ||
      sd_bus_message_open_container(message, SD_BUS_TYPE_STRUCT,
                                    record_signature) < 0)
    return false;

  bool ok = false;
  if (is_volume) {
    ok = append_bytes(message, k_volume_id, sizeof(k_volume_id) - 1) &&
         append_bytes(message, "block-1", 7) &&
         append_bytes(message, "vfat", 4) &&
         append_bytes(message, "uuid-1", 6) &&
         append_bytes(message, "USB test", 8) &&
         sd_bus_message_append(message, "u", 0U) >= 0;
  } else {
    ok = append_bytes(message, k_mount_id, sizeof(k_mount_id) - 1) &&
         append_bytes(message, "/dev/mock", 9) &&
         append_bytes(message, "/run/plainroot-test/mount", 25) &&
         append_bytes(message, "vfat", 4) &&
         sd_bus_message_append(message, "ttuuu", 1ULL, 1ULL, 8U, 1U, 0U) >=
             0;
  }
  if (!ok || sd_bus_message_close_container(message) < 0) return false;
  return sd_bus_message_close_container(message) >= 0;
}

static int get_snapshot(sd_bus_message *call, void *userdata,
                        sd_bus_error *error) {
  (void)userdata;
  (void)error;
  sd_bus_message *reply = NULL;
  int result = sd_bus_message_new_method_return(call, &reply);
  if (result >= 0)
    result = sd_bus_message_append(reply, "txuu", 1ULL, 123456789LL, 0U, 1U);
  if (result >= 0 && !append_empty_array(reply, "(ayayayayu)")) result = -EIO;
  if (result >= 0 && !append_empty_array(reply, "(ayayayaytuuu)"))
    result = -EIO;
  if (result >= 0 &&
      !append_single_record(reply, "ayayayayayu", true))
    result = -EIO;
  if (result >= 0 &&
      !append_single_record(reply, "ayayayayttuuu", false))
    result = -EIO;
  if (result >= 0) result = sd_bus_send(sd_bus_message_get_bus(call), reply, NULL);
  sd_bus_message_unref(reply);
  return result < 0 ? result : 1;
}

static bool read_bytes(sd_bus_message *message, char *buffer, size_t capacity,
                       size_t *size_out) {
  const void *data = NULL;
  size_t size = 0;
  const int result =
      sd_bus_message_read_array(message, SD_BUS_TYPE_BYTE, &data, &size);
  if (result < 0 || size > capacity || (size != 0 && data == NULL))
    return false;
  if (size != 0) memcpy(buffer, data, size);
  *size_out = size;
  return true;
}

static int emit_operation_changed(MockService *service, uint32_t state) {
  sd_bus_message *signal = NULL;
  int result = sd_bus_message_new_signal(service->bus, &signal, k_object_path,
                                         k_interface, "OperationChanged");
  if (result >= 0)
    result = sd_bus_message_append_array(signal, SD_BUS_TYPE_BYTE,
                                         service->operation_id,
                                         strlen(service->operation_id));
  if (result >= 0)
    result = sd_bus_message_append_array(signal, SD_BUS_TYPE_BYTE,
                                         service->operation_object_id,
                                         strlen(service->operation_object_id));
  if (result >= 0)
    result = sd_bus_message_append(signal, "uuut", service->operation_kind,
                                   state, 0U, 2ULL);
  if (result >= 0)
    result = sd_bus_message_set_destination(signal, service->destination);
  if (result >= 0) result = sd_bus_send(service->bus, signal, NULL);
  sd_bus_message_unref(signal);
  return result;
}

static int begin_operation(sd_bus_message *call, MockService *service,
                           uint32_t kind, const char *operation_id,
                           const char *object_id) {
  const char *sender = sd_bus_message_get_sender(call);
  if (sender == NULL || strlen(sender) >= sizeof(service->destination))
    return -EINVAL;
  strcpy(service->destination, sender);
  strcpy(service->operation_id, operation_id);
  strcpy(service->operation_object_id, object_id);
  service->operation_kind = kind;

  int result = emit_operation_changed(service,
                                     PLAINROOT_STORAGE_OPERATION_AUTHORIZING);
  sd_bus_message *reply = NULL;
  if (result >= 0) result = sd_bus_message_new_method_return(call, &reply);
  if (result >= 0)
    result = sd_bus_message_append_array(reply, SD_BUS_TYPE_BYTE,
                                         operation_id, strlen(operation_id));
  if (result >= 0) result = sd_bus_send(service->bus, reply, NULL);
  sd_bus_message_unref(reply);
  if (result < 0) return result;

  service->terminal_pending = true;
  service->terminal_sent = false;
  service->terminal_deadline_ms = monotonic_milliseconds() + 20;
  return 1;
}

static int mount_volume(sd_bus_message *call, void *userdata,
                        sd_bus_error *error) {
  (void)error;
  MockService *service = userdata;
  char volume_id[32] = {0};
  size_t volume_id_size = 0;
  int read_only = 0;
  if (!read_bytes(call, volume_id, sizeof(volume_id), &volume_id_size) ||
      sd_bus_message_read(call, "b", &read_only) <= 0 ||
      volume_id_size != sizeof(k_volume_id) - 1 ||
      memcmp(volume_id, k_volume_id, volume_id_size) != 0)
    return sd_bus_reply_method_errorf(call,
        "org.freedesktop.DBus.Error.InvalidArgs", "invalid mount request");
  ++service->mount_calls;
  service->last_mount_read_only = read_only != 0;
  return begin_operation(call, service, PLAINROOT_STORAGE_OPERATION_MOUNT,
                         "op1", volume_id);
}

static int unmount_mount(sd_bus_message *call, void *userdata,
                         sd_bus_error *error) {
  (void)error;
  MockService *service = userdata;
  char mount_id[32] = {0};
  size_t mount_id_size = 0;
  if (!read_bytes(call, mount_id, sizeof(mount_id), &mount_id_size) ||
      mount_id_size != sizeof(k_mount_id) - 1 ||
      memcmp(mount_id, k_mount_id, mount_id_size) != 0)
    return sd_bus_reply_method_errorf(call,
        "org.freedesktop.DBus.Error.InvalidArgs", "invalid unmount request");
  ++service->unmount_calls;
  return begin_operation(call, service, PLAINROOT_STORAGE_OPERATION_UNMOUNT,
                         "op2", mount_id);
}

static const sd_bus_vtable k_vtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("GetSnapshot", "",
        "txuua(ayayayayu)a(ayayayaytuuu)a(ayayayayayu)a(ayayayayttuuu)",
        get_snapshot, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("MountVolume", "ayb", "ay", mount_volume,
                  SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("UnmountMount", "ay", "ay", unmount_mount,
                  SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_SIGNAL("SnapshotChanged", "tu", 0),
    SD_BUS_SIGNAL("OperationChanged", "ayayuuut", 0),
    SD_BUS_VTABLE_END,
};

static bool start_mock(MockService *service) {
  if (sd_bus_open_user(&service->bus) < 0) return false;
  if (sd_bus_add_object_vtable(service->bus, &service->slot, k_object_path,
                               k_interface, k_vtable, service) < 0)
    return false;
  return sd_bus_request_name(service->bus, k_bus_name, 0) >= 0;
}

static void stop_mock(MockService *service) {
  sd_bus_slot_unref(service->slot);
  sd_bus_flush_close_unref(service->bus);
  service->slot = NULL;
  service->bus = NULL;
}

static bool run_cli(MockService *service, const char *executable,
                    const char *operation, char *output, size_t output_size,
                    int *exit_status) {
  int output_pipe[2];
  if (pipe(output_pipe) != 0) return false;
  const pid_t child = fork();
  if (child < 0) {
    close(output_pipe[0]);
    close(output_pipe[1]);
    return false;
  }
  if (child == 0) {
    close(output_pipe[0]);
    (void)dup2(output_pipe[1], STDOUT_FILENO);
    (void)dup2(output_pipe[1], STDERR_FILENO);
    close(output_pipe[1]);
    if (strcmp(operation, "mount") == 0) {
      char *const arguments[] = {(char *)executable, "--json", "storage",
          "mount", "766f6c756d652d31", "--read-only", NULL};
      execv(executable, arguments);
    } else {
      char *const arguments[] = {(char *)executable, "--json", "storage",
          "unmount", "6d6f756e742d31", "--yes", NULL};
      execv(executable, arguments);
    }
    _exit(127);
  }

  close(output_pipe[1]);
  size_t used = 0;
  bool child_done = false;
  int child_status = 0;
  const int64_t deadline = monotonic_milliseconds() + 8000;
  while (!child_done && monotonic_milliseconds() < deadline) {
    int processed;
    do {
      processed = sd_bus_process(service->bus, NULL);
    } while (processed > 0);
    if (processed < 0) break;

    if (service->terminal_pending && !service->terminal_sent &&
        monotonic_milliseconds() >= service->terminal_deadline_ms) {
      const int result = emit_operation_changed(
          service, PLAINROOT_STORAGE_OPERATION_SUCCEEDED);
      if (result < 0) break;
      service->terminal_sent = true;
    }

    const int waited = waitpid(child, &child_status, WNOHANG);
    if (waited == child) {
      child_done = true;
      break;
    }
    if (waited < 0 && errno != EINTR) break;

    const int fd = sd_bus_get_fd(service->bus);
    const int events = sd_bus_get_events(service->bus);
    if (fd < 0 || events < 0) break;
    struct pollfd descriptor = {fd, (short)events, 0};
    if (poll(&descriptor, 1, 5) < 0 && errno != EINTR) break;
  }

  if (!child_done) {
    (void)kill(child, SIGKILL);
    (void)waitpid(child, &child_status, 0);
  }
  for (;;) {
    ssize_t count = read(output_pipe[0], output + used,
                         output_size > used ? output_size - used - 1 : 0);
    if (count > 0) {
      used += (size_t)count;
      if (used + 1 >= output_size) break;
      continue;
    }
    if (count < 0 && errno == EINTR) continue;
    break;
  }
  close(output_pipe[0]);
  if (output_size != 0) output[used] = '\0';
  *exit_status = WIFEXITED(child_status) ? WEXITSTATUS(child_status) : 128;
  return child_done;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: storage_cli_test PLAINROOT_CTL\n");
    return 2;
  }
  const char *session_bus = getenv("DBUS_SESSION_BUS_ADDRESS");
  if (session_bus == NULL || setenv("DBUS_SYSTEM_BUS_ADDRESS", session_bus, 1) != 0) {
    fprintf(stderr, "FAIL: set private system bus address\n");
    return 1;
  }

  MockService service = {0};
  if (!require(start_mock(&service), "start private mock Storaged")) {
    stop_mock(&service);
    return 1;
  }

  char output[2048] = {0};
  int status = 0;
  bool passed = run_cli(&service, argv[1], "mount", output,
                        sizeof(output), &status) &&
      require(status == 0, "read-only mount command succeeds") &&
      require(service.mount_calls == 1 && service.last_mount_read_only,
              "CLI sends the selected volume with the read-only flag") &&
      require(strstr(output,
          "\"operation\":\"mount\",\"operation_id\":\"6f7031\",\"state\":\"succeeded\"") != NULL,
          "mount command prints its completed operation as JSON");
  if (!passed) fprintf(stderr, "mount output: %s\n", output);

  if (passed) {
    output[0] = '\0';
    status = 0;
    passed = run_cli(&service, argv[1], "unmount", output,
                     sizeof(output), &status) &&
        require(status == 0, "normal unmount command succeeds") &&
        require(service.unmount_calls == 1,
                "CLI sends the selected mount to normal unmount") &&
        require(strstr(output,
            "\"operation\":\"unmount\",\"operation_id\":\"6f7032\",\"state\":\"succeeded\"") != NULL,
            "unmount command prints its completed operation as JSON");
    if (!passed) fprintf(stderr, "unmount output: %s\n", output);
  }

  stop_mock(&service);
  return passed ? 0 : 1;
}
