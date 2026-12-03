#define _POSIX_C_SOURCE 200809L
#include "commands.h"
#include "json_output.h"

#include <plainroot/auth/github_device.h>

#include <jansson.h>

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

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
    case PLAINROOT_AUTH_INTERACTION_REQUIRED:
      return cli_print_error(format, CLI_EXIT_SERVICE_UNAVAILABLE, "keyring_interaction_required",
                             CLI_TR("The desktop keyring needs confirmation."));
    case PLAINROOT_AUTH_CANCELLED:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "operation_cancelled",
                             CLI_TR("The operation was canceled."));
    case PLAINROOT_AUTH_STORE_UNAVAILABLE:
      return cli_print_error(format, CLI_EXIT_SERVICE_UNAVAILABLE, "keyring_unavailable",
                             CLI_TR("The desktop keyring is unavailable."));
    case PLAINROOT_AUTH_AMBIGUOUS:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "credential_ambiguous",
                             CLI_TR("More than one credential matches the GitHub profile."));
    case PLAINROOT_AUTH_REAUTHORIZATION_REQUIRED:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "github_sign_in_required",
                             CLI_TR("Sign in to GitHub again for this profile."));
    case PLAINROOT_AUTH_PROFILE_BUSY:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "auth_profile_busy",
                             CLI_TR("Another operation is using this GitHub profile. Try again."));
    default:
      if (status == 401 || status == 403)
        return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "github_access_denied",
                               CLI_TR("GitHub denied access for the selected profile."));
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "github_repositories_failed",
                             CLI_TR("Could not list GitHub repositories."));
  }
}

int cli_run_auth_github_status(const char *name, bool oauth, cli_output_format format) {
  plainroot_auth_profile *profile = NULL;
  plainroot_auth_result_v1 result = plainroot_auth_profile_open_v1(
      oauth ? PLAINROOT_AUTH_GITHUB_OAUTH_DEVICE : PLAINROOT_AUTH_GITHUB_PAT,
      name, strlen(name), &profile);
  if (result != PLAINROOT_AUTH_OK) return report_failure(format, result, 0);

  plainroot_auth_profile_view_v1 view = {.struct_size = sizeof(view)};
  result = plainroot_auth_profile_get_view_v1(profile, NULL, &view);
  plainroot_auth_profile_destroy_v1(profile);
  switch (result) {
    case PLAINROOT_AUTH_OK:
      break;
    case PLAINROOT_AUTH_MISSING:
    case PLAINROOT_AUTH_LOCKED:
    case PLAINROOT_AUTH_INTERACTION_REQUIRED:
    case PLAINROOT_AUTH_CANCELLED:
    case PLAINROOT_AUTH_STORE_UNAVAILABLE:
    case PLAINROOT_AUTH_AMBIGUOUS:
    case PLAINROOT_AUTH_PROFILE_BUSY:
    case PLAINROOT_AUTH_REAUTHORIZATION_REQUIRED:
      return report_failure(format, result, 0);
    default:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "github_profile_status_failed",
                             CLI_TR("Could not inspect the GitHub profile."));
  }

  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"profile\":", stdout);
    cli_write_json_string(stdout, view.name);
    fputs(",\"method\":", stdout);
    cli_write_json_string(stdout, oauth ? "oauth-device" : "personal-access-token");
    fputs(",\"resource_origin\":", stdout);
    cli_write_json_string(stdout, view.resource_origin);
    fputs(",\"verified_account_id\":", stdout);
    if (view.verified_account_id != 0) printf("%" PRIu64, view.verified_account_id);
    else fputs("null", stdout);
    fputs(",\"refresh_expires_unix_seconds\":", stdout);
    if (view.refresh_expires_unix_seconds > 0) printf("%" PRId64, view.refresh_expires_unix_seconds);
    else fputs("null", stdout);
    puts("}");
  } else {
    printf(CLI_TR("GitHub profile %s has a credential in the desktop keyring."), view.name);
    putchar('\n');
    if (view.verified_account_id != 0) {
      char account[24];
      snprintf(account, sizeof(account), "%" PRIu64, view.verified_account_id);
      printf(CLI_TR("Verified GitHub account ID %s."), account);
      putchar('\n');
    }
  }
  return CLI_EXIT_OK;
}

int cli_run_auth_github_repos(const char *name, bool oauth, cli_output_format format) {
  plainroot_auth_profile *profile = NULL;
  plainroot_auth_result_v1 result = plainroot_auth_profile_open_v1(
      oauth ? PLAINROOT_AUTH_GITHUB_OAUTH_DEVICE : PLAINROOT_AUTH_GITHUB_PAT,
      name, strlen(name), &profile);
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


static int report_sign_in_failure(cli_output_format format, plainroot_auth_result_v1 result) {
  switch (result) {
    case PLAINROOT_AUTH_AUTHORIZATION_DENIED:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "github_sign_in_denied",
                             CLI_TR("GitHub sign-in was denied."));
    case PLAINROOT_AUTH_AUTHORIZATION_EXPIRED:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "github_sign_in_expired",
                             CLI_TR("The GitHub sign-in code expired. Start sign-in again."));
    case PLAINROOT_AUTH_ACCOUNT_MISMATCH:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "github_account_mismatch",
                             CLI_TR("The saved profile belongs to a different GitHub account or app."));
    case PLAINROOT_AUTH_LOCKED:
    case PLAINROOT_AUTH_INTERACTION_REQUIRED:
    case PLAINROOT_AUTH_CANCELLED:
    case PLAINROOT_AUTH_STORE_UNAVAILABLE:
    case PLAINROOT_AUTH_AMBIGUOUS:
    case PLAINROOT_AUTH_PROFILE_BUSY:
    case PLAINROOT_AUTH_REAUTHORIZATION_REQUIRED:
      return report_failure(format, result, 0);
    default:
      return cli_print_error(format, CLI_EXIT_OPERATION_FAILED, "github_sign_in_failed",
                             CLI_TR("Could not complete GitHub sign-in."));
  }
}

int cli_run_auth_github_sign_in(const char *name, const char *client_id, cli_output_format format) {
  plainroot_auth_profile *profile = NULL;
  plainroot_auth_github_device *device = NULL;
  plainroot_auth_result_v1 result = plainroot_auth_profile_open_v1(
      PLAINROOT_AUTH_GITHUB_OAUTH_DEVICE, name, strlen(name), &profile);
  if (result != PLAINROOT_AUTH_OK) return report_failure(format, result, 0);

  result = plainroot_auth_github_device_begin_v1(client_id, strlen(client_id), NULL, &device);
  if (result == PLAINROOT_AUTH_INVALID_ARGUMENT) {
    plainroot_auth_profile_destroy_v1(profile);
    return cli_print_error(format, CLI_EXIT_USAGE, "invalid_github_client_id",
                           CLI_TR("The GitHub App client ID is invalid."));
  }
  plainroot_auth_github_device_view_v1 view = {.struct_size = sizeof(view)};
  if (result == PLAINROOT_AUTH_OK) {
    result = plainroot_auth_github_device_get_view_v1(device, &view);
    if (result == PLAINROOT_AUTH_OK) {
      fprintf(stderr, CLI_TR("Open %s in your browser and enter the code %s."),
              view.verification_url, view.user_code);
      fputc('\n', stderr);
      result = PLAINROOT_AUTH_AUTHORIZATION_PENDING;
    }
  }
  while (result == PLAINROOT_AUTH_AUTHORIZATION_PENDING) {
    const uint32_t seconds = view.poll_after_seconds < view.valid_for_seconds
        ? view.poll_after_seconds : view.valid_for_seconds;
    struct timespec delay = {.tv_sec = seconds};
    while (nanosleep(&delay, &delay) != 0 && errno == EINTR) {}
    result = plainroot_auth_github_device_poll_v1(device, NULL);
    if (result == PLAINROOT_AUTH_AUTHORIZATION_PENDING) {
      const plainroot_auth_result_v1 refreshed = plainroot_auth_github_device_get_view_v1(device, &view);
      if (refreshed != PLAINROOT_AUTH_OK) result = refreshed;
    }
  }

  if (result == PLAINROOT_AUTH_OK) {
    result = plainroot_auth_github_device_get_view_v1(device, &view);
    if (result == PLAINROOT_AUTH_OK) {
      plainroot_auth_operation *operation = plainroot_auth_operation_create_interactive_v1();
      result = operation ? plainroot_auth_github_device_save_v1(device, profile, operation)
                         : PLAINROOT_AUTH_OUT_OF_MEMORY;
      if (result == PLAINROOT_AUTH_LOCKED) {
        result = plainroot_auth_profile_unlock_v1(profile, operation);
        if (result == PLAINROOT_AUTH_OK)
          result = plainroot_auth_github_device_save_v1(device, profile, operation);
      }
      plainroot_auth_operation_destroy_v1(operation);
    }
  }
  plainroot_auth_github_device_destroy_v1(device);
  plainroot_auth_profile_destroy_v1(profile);
  if (result != PLAINROOT_AUTH_OK) return report_sign_in_failure(format, result);
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"profile\":", stdout);
    cli_write_json_string(stdout, name);
    fputs(",\"login\":", stdout);
    cli_write_json_string(stdout, view.login);
    puts("}");
  } else {
    printf(CLI_TR("Saved the GitHub profile %s for %s."), name, view.login);
    putchar('\n');
  }
  return CLI_EXIT_OK;
}


int cli_run_auth_github_remove(const char *name, bool oauth, cli_output_format format) {
  plainroot_auth_profile *profile = NULL;
  const uint32_t provider = oauth ? PLAINROOT_AUTH_GITHUB_OAUTH_DEVICE : PLAINROOT_AUTH_GITHUB_PAT;
  plainroot_auth_result_v1 result = plainroot_auth_profile_open_v1(
      provider, name, strlen(name), &profile);
  if (result != PLAINROOT_AUTH_OK) return report_failure(format, result, 0);
  plainroot_auth_operation *operation = plainroot_auth_operation_create_interactive_v1();
  result = operation ? plainroot_auth_profile_remove_credential_v1(profile, operation)
                     : PLAINROOT_AUTH_OUT_OF_MEMORY;
  if (result == PLAINROOT_AUTH_LOCKED) {
    result = plainroot_auth_profile_unlock_v1(profile, operation);
    if (result == PLAINROOT_AUTH_OK)
      result = plainroot_auth_profile_remove_credential_v1(profile, operation);
  }
  plainroot_auth_operation_destroy_v1(operation);
  plainroot_auth_profile_destroy_v1(profile);
  if (result != PLAINROOT_AUTH_OK) return report_failure(format, result, 0);
  if (format == CLI_OUTPUT_JSON) {
    fputs("{\"schema_version\":1,\"removed\":true,\"profile\":", stdout);
    cli_write_json_string(stdout, name);
    puts("}");
  } else {
    printf(CLI_TR("Removed the local GitHub credential for %s."), name);
    putchar('\n');
  }
  return CLI_EXIT_OK;
}
