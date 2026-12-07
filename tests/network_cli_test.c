#define _POSIX_C_SOURCE 200809L

#include <plainroot/storage/network_client.h>

#include <systemd/sd-bus-vtable.h>
#include <systemd/sd-bus.h>

#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static const char k_bus_name[] = "org.plainroot.Networkd";
static const char k_object_path[] = "/org/plainroot/Networkd";
static const char k_interface[] = "org.plainroot.Networkd1";
static const char k_connect_operation[] = "11111111111111111111111111111111";
static const char k_disconnect_operation[] = "22222222222222222222222222222222";
static const char k_mount_id[] = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
static const char k_mount_path[] = "/run/user/1000/plainroot/network/test-mount";

#define CHECK(expression)                                                      \
  do {                                                                         \
    if (!(expression)) {                                                       \
      fprintf(stderr, "CHECK failed at %s:%d: %s\n", __FILE__, __LINE__,    \
              #expression);                                                   \
      return false;                                                            \
    }                                                                          \
  } while (0)

typedef struct {
  sd_bus *bus;
  sd_bus_slot *slot;
  pthread_t worker;
  atomic_bool stopping;
  pthread_mutex_t mutex;
  char host[256];
  char username[256];
  char remote_path[1024];
  uint16_t port;
  unsigned int connect_calls;
  unsigned int disconnect_calls;
} mock_networkd;

static int get_mounts(sd_bus_message *call, void *userdata, sd_bus_error *error) {
  mock_networkd *service = userdata;
  (void)error;
  sd_bus_message *reply = NULL;
  int result = sd_bus_message_new_method_return(call, &reply);
  if (result >= 0) result = sd_bus_message_append(reply, "t", (uint64_t)7);
  if (result >= 0)
    result = sd_bus_message_open_container(reply, SD_BUS_TYPE_ARRAY,
                                           "(sssss)");
  if (result >= 0)
    result = sd_bus_message_open_container(reply, SD_BUS_TYPE_STRUCT,
                                           "sssss");
  if (result >= 0)
    result = sd_bus_message_append(reply, "sssss", k_mount_id, k_mount_path,
                                   "files.example", "alex", "/documents");
  if (result >= 0) result = sd_bus_message_close_container(reply);
  if (result >= 0) result = sd_bus_message_close_container(reply);
  if (result >= 0) result = sd_bus_send(service->bus, reply, NULL);
  sd_bus_message_unref(reply);
  return result < 0 ? result : 1;
}

static int emit_terminal(sd_bus *bus, const char *operation_id,
                         uint32_t operation_kind) {
  return sd_bus_emit_signal(
      bus, k_object_path, k_interface, "OperationChanged", "ssuuus",
      operation_id, k_mount_id, operation_kind,
      PLAINROOT_STORAGE_NETWORK_OPERATION_SUCCEEDED,
      PLAINROOT_STORAGE_NETWORK_OPERATION_ERROR_NONE, k_mount_path);
}

static int connect_sftp(sd_bus_message *call, void *userdata,
                        sd_bus_error *error) {
  mock_networkd *service = userdata;
  (void)error;
  const char *host = NULL;
  const char *username = NULL;
  const char *remote_path = NULL;
  uint16_t port = 0;
  const int read_result =
      sd_bus_message_read(call, "ssqs", &host, &username, &port, &remote_path);
  if (read_result <= 0 || host == NULL || username == NULL ||
      remote_path == NULL)
    return sd_bus_reply_method_errorf(
        call, "org.plainroot.Networkd.Error.InvalidRequest", "bad endpoint");
  pthread_mutex_lock(&service->mutex);
  snprintf(service->host, sizeof(service->host), "%s", host);
  snprintf(service->username, sizeof(service->username), "%s", username);
  snprintf(service->remote_path, sizeof(service->remote_path), "%s", remote_path);
  service->port = port;
  service->connect_calls++;
  pthread_mutex_unlock(&service->mutex);
  int result = sd_bus_reply_method_return(call, "s", k_connect_operation);
  if (result >= 0)
    result = emit_terminal(service->bus, k_connect_operation,
                           PLAINROOT_STORAGE_NETWORK_OPERATION_CONNECT);
  return result < 0 ? result : 1;
}

static int disconnect_sftp(sd_bus_message *call, void *userdata,
                           sd_bus_error *error) {
  mock_networkd *service = userdata;
  (void)error;
  const char *mount_id = NULL;
  if (sd_bus_message_read(call, "s", &mount_id) <= 0 || mount_id == NULL)
    return sd_bus_reply_method_errorf(
        call, "org.plainroot.Networkd.Error.InvalidRequest", "bad mount ID");
  if (strcmp(mount_id, k_mount_id) != 0)
    return sd_bus_reply_method_errorf(
        call, "org.plainroot.Networkd.Error.NotFound", "unknown mount");
  pthread_mutex_lock(&service->mutex);
  service->disconnect_calls++;
  pthread_mutex_unlock(&service->mutex);
  int result = sd_bus_reply_method_return(call, "s", k_disconnect_operation);
  if (result >= 0)
    result = emit_terminal(service->bus, k_disconnect_operation,
                           PLAINROOT_STORAGE_NETWORK_OPERATION_DISCONNECT);
  return result < 0 ? result : 1;
}

static int get_operation(sd_bus_message *call, void *userdata,
                         sd_bus_error *error) {
  (void)userdata;
  (void)error;
  const char *operation_id = NULL;
  if (sd_bus_message_read(call, "s", &operation_id) <= 0 ||
      operation_id == NULL)
    return sd_bus_reply_method_errorf(
        call, "org.plainroot.Networkd.Error.InvalidRequest", "bad operation ID");
  if (strcmp(operation_id, k_connect_operation) != 0 &&
      strcmp(operation_id, k_disconnect_operation) != 0)
    return sd_bus_reply_method_errorf(
        call, "org.plainroot.Networkd.Error.NotFound", "unknown operation");
  const uint32_t kind = strcmp(operation_id, k_connect_operation) == 0
                            ? PLAINROOT_STORAGE_NETWORK_OPERATION_CONNECT
                            : PLAINROOT_STORAGE_NETWORK_OPERATION_DISCONNECT;
  return sd_bus_reply_method_return(
      call, "uuuss", kind, PLAINROOT_STORAGE_NETWORK_OPERATION_SUCCEEDED,
      PLAINROOT_STORAGE_NETWORK_OPERATION_ERROR_NONE, k_mount_id, k_mount_path);
}

static const sd_bus_vtable k_vtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("ConnectSftp", "ssqs", "s", connect_sftp,
                  SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("DisconnectSftp", "s", "s", disconnect_sftp,
                  SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("GetOperation", "s", "uuuss", get_operation,
                  SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("GetMounts", "", "ta(sssss)", get_mounts,
                  SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_SIGNAL("OperationChanged", "ssuuus", 0),
    SD_BUS_SIGNAL("MountsChanged", "t", 0),
    SD_BUS_VTABLE_END,
};

static void *networkd_worker(void *userdata) {
  mock_networkd *service = userdata;
  while (!atomic_load(&service->stopping)) {
    for (;;) {
      const int processed = sd_bus_process(service->bus, NULL);
      if (processed <= 0) break;
    }
    (void)sd_bus_wait(service->bus, 10000U);
  }
  return NULL;
}

static bool start_service(mock_networkd *service) {
  if (sd_bus_open_user(&service->bus) < 0) return false;
  if (sd_bus_add_object_vtable(service->bus, &service->slot, k_object_path,
                               k_interface, k_vtable, service) < 0)
    return false;
  if (sd_bus_request_name(service->bus, k_bus_name, 0) < 0) return false;
  if (pthread_create(&service->worker, NULL, networkd_worker, service) != 0)
    return false;
  return true;
}

static void stop_service(mock_networkd *service) {
  atomic_store(&service->stopping, true);
  if (service->worker) pthread_join(service->worker, NULL);
  service->slot = sd_bus_slot_unref(service->slot);
  service->bus = sd_bus_flush_close_unref(service->bus);
  pthread_mutex_destroy(&service->mutex);
}

typedef struct {
  int status;
  char *output;
} process_result;

static process_result run_cli(const char *binary, const char *const args[]) {
  int pipe_fds[2] = {-1, -1};
  if (pipe(pipe_fds) != 0) return (process_result){-1, NULL};
  const pid_t child = fork();
  if (child == 0) {
    close(pipe_fds[0]);
    dup2(pipe_fds[1], STDOUT_FILENO);
    dup2(pipe_fds[1], STDERR_FILENO);
    close(pipe_fds[1]);
    char *argv[16] = {(char *)binary};
    size_t index = 0;
    while (args[index] != NULL && index < 14) {
      argv[index + 1] = (char *)args[index];
      index++;
    }
    argv[index + 1] = NULL;
    execv(binary, argv);
    _exit(127);
  }
  close(pipe_fds[1]);
  if (child < 0) {
    close(pipe_fds[0]);
    return (process_result){-1, NULL};
  }
  size_t length = 0;
  size_t capacity = 1024;
  char *output = malloc(capacity);
  if (output == NULL) return (process_result){-1, NULL};
  for (;;) {
    if (capacity - length < 512) {
      capacity *= 2;
      char *grown = realloc(output, capacity);
      if (grown == NULL) {
        free(output);
        close(pipe_fds[0]);
        return (process_result){-1, NULL};
      }
      output = grown;
    }
    const ssize_t count = read(pipe_fds[0], output + length,
                               capacity - length - 1);
    if (count > 0) length += (size_t)count;
    else if (count < 0 && errno == EINTR) continue;
    else break;
  }
  close(pipe_fds[0]);
  output[length] = '\0';
  int status = 0;
  if (waitpid(child, &status, 0) < 0) {
    free(output);
    return (process_result){-1, NULL};
  }
  return (process_result){WIFEXITED(status) ? WEXITSTATUS(status) : 128,
                          output};
}

static char *hex_id(const char *id) {
  static const char digits[] = "0123456789abcdef";
  const size_t length = strlen(id);
  char *output = malloc(length * 2 + 1);
  if (output == NULL) return NULL;
  for (size_t index = 0; index < length; index++) {
    const unsigned char value = (unsigned char)id[index];
    output[index * 2] = digits[value >> 4];
    output[index * 2 + 1] = digits[value & 0x0f];
  }
  output[length * 2] = '\0';
  return output;
}

static bool run_tests(const char *binary, mock_networkd *service) {
  process_result result = run_cli(binary, (const char *const[]){
      "--json", "network", "list", NULL});
  CHECK(result.status == 0);
  CHECK(strstr(result.output, "\"schema_version\":1") != NULL);
  char *encoded_mount_id = hex_id(k_mount_id);
  CHECK(encoded_mount_id != NULL);
  CHECK(strstr(result.output, encoded_mount_id) != NULL);
  CHECK(strstr(result.output, "files.example") != NULL);
  free(encoded_mount_id);
  free(result.output);

  result = run_cli(binary, (const char *const[]){
      "--json", "network", "connect", "sftp", "files.example",
      "--username", "alex", "--port", "2222", "--remote-path",
      "/documents", NULL});
  CHECK(result.status == 0);
  CHECK(strstr(result.output, "\"state\":\"succeeded\"") != NULL);
  CHECK(strstr(result.output, "\"mount_path\":\"/run/user/1000/plainroot/network/test-mount\"") != NULL);
  free(result.output);
  pthread_mutex_lock(&service->mutex);
  const bool endpoint_ok = service->connect_calls == 1U &&
                           strcmp(service->host, "files.example") == 0 &&
                           strcmp(service->username, "alex") == 0 &&
                           service->port == 2222U &&
                           strcmp(service->remote_path, "/documents") == 0;
  pthread_mutex_unlock(&service->mutex);
  CHECK(endpoint_ok);

  encoded_mount_id = hex_id(k_mount_id);
  CHECK(encoded_mount_id != NULL);
  result = run_cli(binary, (const char *const[]){
      "--json", "network", "disconnect", encoded_mount_id, "--yes", NULL});
  CHECK(result.status == 0);
  CHECK(strstr(result.output, "\"operation\":\"disconnect\"") != NULL);
  CHECK(strstr(result.output, "\"state\":\"succeeded\"") != NULL);
  free(result.output);

  char invalid_mount_id[2 * (sizeof(k_mount_id) - 1) + sizeof("00")];
  snprintf(invalid_mount_id, sizeof(invalid_mount_id), "%s00", encoded_mount_id);
  free(encoded_mount_id);
  result = run_cli(binary, (const char *const[]){
      "--json", "network", "disconnect", invalid_mount_id, "--yes", NULL});
  CHECK(result.status == 2);
  CHECK(strstr(result.output, "\"code\":\"invalid_argument\"") != NULL);
  free(result.output);
  pthread_mutex_lock(&service->mutex);
  const bool disconnect_ok = service->disconnect_calls == 1U;
  pthread_mutex_unlock(&service->mutex);
  CHECK(disconnect_ok);

  result = run_cli(binary, (const char *const[]){
      "network", "connect", "sftp", "files.example", "--port", "65536", NULL});
  CHECK(result.status == 2);
  free(result.output);
  encoded_mount_id = hex_id(k_mount_id);
  CHECK(encoded_mount_id != NULL);
  result = run_cli(binary, (const char *const[]){
      "network", "disconnect", encoded_mount_id, NULL});
  CHECK(result.status == 2);
  free(result.output);
  free(encoded_mount_id);
  return true;
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  mock_networkd service = {0};
  if (pthread_mutex_init(&service.mutex, NULL) != 0) return 1;
  atomic_init(&service.stopping, false);
  if (!start_service(&service)) {
    stop_service(&service);
    return 1;
  }
  const bool passed = run_tests(argv[1], &service);
  stop_service(&service);
  return passed ? 0 : 1;
}
