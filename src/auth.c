#include "commands.h"
#include "json_output.h"

#include <plainroot/auth/provider.h>

#include <jansson.h>

#include <stdio.h>
#include <string.h>

typedef struct {
  uint32_t status;
  json_t *repositories;
} repository_response;

static int receive_repositories(const plainroot_auth_provider_event_v1 *event, void *data) {
  if (event->kind != PLAINROOT_AUTH_PROVIDER_COMPLETE) return 1;
  repository_response *response = data;
  response->status = event->http_status;
  if (event->http_status == 200 && event->data != NULL)
    response->repositories = json_loadb(event->data, event->data_size,
                                        JSON_REJECT_DUPLICATES, NULL);
  return 1;
}

static bool repository_name_valid(const char *name, size_t length) {
  if (name == NULL || length < 3 || length > 160) return false;
  bool separator = false;
  for (size_t index = 0; index < length; index++) {
    const unsigned char byte = name[index];
    if (byte == '/' && !separator && index > 0 && index + 1 < length) {
      separator = true;
      continue;
    }
    if (!((byte >= '0' && byte <= '9') || (byte >= 'A' && byte <= 'Z') ||
          (byte >= 'a' && byte <= 'z') || byte == '-' || byte == '_' || byte == '.'))
      return false;
  }
  return separator;
}

static int report_failure(cli_output_format format, plainroot_auth_result_v1 result,
                          uint32_t status) {
  switch (result) {
    case PLAINROOT_AUTH_INVALID_ARGUMENT:
      return cli_print_error(format, CLI_EXIT_USAGE, "invalid_auth_profile",
                             CLI_TR("The GitHub profile name is invalid."));
    case PLAINROOT_AUTH_MISSING:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "credential_missing",
                             CLI_TR("The GitHub profile has no saved credential."));
    case PLAINROOT_AUTH_LOCKED:
      return cli_print_error(format, CLI_EXIT_SERVICE_UNAVAILABLE, "keyring_locked",
                             CLI_TR("Unlock the desktop keyring and try again."));
    case PLAINROOT_AUTH_STORE_UNAVAILABLE:
      return cli_print_error(format, CLI_EXIT_SERVICE_UNAVAILABLE, "keyring_unavailable",
                             CLI_TR("The desktop keyring is unavailable."));
    case PLAINROOT_AUTH_AMBIGUOUS:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "credential_ambiguous",
                             CLI_TR("More than one credential matches the GitHub profile."));
    default:
      if (status == 401 || status == 403)
        return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "github_access_denied",
                               CLI_TR("GitHub denied access for the selected profile."));
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "github_repositories_failed",
                             CLI_TR("Could not list GitHub repositories."));
  }
}

int cli_run_auth_github_repos(const char *name, cli_output_format format) {
  plainroot_auth_profile *profile = NULL;
  plainroot_auth_result_v1 result = plainroot_auth_profile_open_v1(
      PLAINROOT_AUTH_GITHUB_PAT, name, strlen(name), &profile);
  if (result != PLAINROOT_AUTH_OK) return report_failure(format, result, 0);

  const plainroot_auth_provider_request_options_v1 request = {
      sizeof(request), PLAINROOT_AUTH_GITHUB_RECENT_REPOSITORIES, NULL, 0};
  repository_response response = {0};
  result = plainroot_auth_provider_request_v1(
      profile, &request, receive_repositories, &response, NULL);
  plainroot_auth_profile_destroy_v1(profile);

  const size_t count = json_array_size(response.repositories);
  bool valid = result == PLAINROOT_AUTH_OK && response.status == 200 &&
      json_is_array(response.repositories) && count <= 30;
  for (size_t index = 0; valid && index < count; index++) {
    const json_t *entry = json_array_get(response.repositories, index);
    const json_t *full_name = json_object_get(entry, "full_name");
    valid = repository_name_valid(json_string_value(full_name), json_string_length(full_name));
  }
  if (!valid) {
    json_decref(response.repositories);
    return report_failure(format, result, response.status);
  }

  if (format == CLI_OUTPUT_JSON) fputs("{\"schema_version\":1,\"repositories\":[", stdout);
  for (size_t index = 0; index < count; index++) {
    const json_t *entry = json_array_get(response.repositories, index);
    const char *name = json_string_value(json_object_get(entry, "full_name"));
    if (format == CLI_OUTPUT_JSON) {
      if (index != 0) putchar(',');
      cli_write_json_string(stdout, name);
    } else {
      puts(name);
    }
  }
  if (format == CLI_OUTPUT_JSON) puts("]}");
  json_decref(response.repositories);
  return CLI_EXIT_OK;
}
