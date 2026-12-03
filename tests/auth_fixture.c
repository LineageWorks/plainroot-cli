#include <plainroot/auth/provider.h>

#include <stdlib.h>
#include <string.h>

plainroot_auth_result_v1 plainroot_auth_provider_request_v1(
    const plainroot_auth_profile *profile,
    const plainroot_auth_provider_request_options_v1 *options,
    plainroot_auth_provider_event_fn_v1 callback, void *user_data,
    plainroot_auth_operation *operation) {
  (void)operation;
  if (profile == NULL || options == NULL || options->struct_size != sizeof(*options) ||
      options->action != PLAINROOT_AUTH_GITHUB_RECENT_REPOSITORIES ||
      options->body != NULL || options->body_size != 0 || callback == NULL)
    return PLAINROOT_AUTH_INVALID_ARGUMENT;
  const char *scenario = getenv("PLAINROOT_CLI_AUTH_SCENARIO");
  if (scenario != NULL && strcmp(scenario, "locked") == 0)
    return PLAINROOT_AUTH_LOCKED;

  const char *json = "[{\"full_name\":\"fixture/alpha\"},{\"full_name\":\"fixture/beta\"}]";
  if (scenario != NULL && strcmp(scenario, "unsafe-name") == 0)
    json = "[{\"full_name\":\"fixture/alpha\"},{\"full_name\":\"fixture/\\u001bbad\"}]";
  const plainroot_auth_provider_event_v1 event = {
      sizeof(event), PLAINROOT_AUTH_PROVIDER_COMPLETE, 200, 0, json, strlen(json)};
  return callback(&event, user_data) ? PLAINROOT_AUTH_OK : PLAINROOT_AUTH_CANCELLED;
}

plainroot_auth_result_v1 plainroot_auth_profile_get_view_v1(
    const plainroot_auth_profile *profile, plainroot_auth_operation *operation,
    plainroot_auth_profile_view_v1 *out_view) {
  (void)operation;
  if (profile == NULL || out_view == NULL || out_view->struct_size < sizeof(*out_view))
    return PLAINROOT_AUTH_INVALID_ARGUMENT;
  const char *scenario = getenv("PLAINROOT_CLI_AUTH_SCENARIO");
  if (scenario != NULL && strcmp(scenario, "locked") == 0) return PLAINROOT_AUTH_LOCKED;
  strcpy(out_view->name, "fixture");
  strcpy(out_view->resource_origin, "https://api.github.com");
  out_view->verified_account_id = 12345;
  out_view->refresh_expires_unix_seconds = 1999999999;
  return PLAINROOT_AUTH_OK;
}
