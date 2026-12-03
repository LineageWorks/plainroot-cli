#!/usr/bin/env bash
set -euo pipefail

fixture=$1
cli=$2
export LD_PRELOAD="$fixture"
export PLAINROOT_CLI_AUTH_SCENARIO=success

names=$("$cli" auth github repos fixture)
[[ "$names" == $'fixture/alpha\nfixture/beta' ]]
json=$("$cli" --json auth github repos fixture)
[[ "$json" == '{"schema_version":1,"repositories":["fixture/alpha","fixture/beta"]}' ]]
oauth=$("$cli" --json auth github repos --oauth fixture)
[[ "$oauth" == "$json" ]]

profile=$("$cli" --json auth github status fixture --oauth)
[[ "$profile" == '{"schema_version":1,"profile":"fixture","method":"oauth-device","resource_origin":"https://api.github.com","verified_account_id":12345,"refresh_expires_unix_seconds":1999999999}' ]]

export PLAINROOT_CLI_AUTH_SCENARIO=locked
status=0
locked=$("$cli" --json auth github repos fixture 2>&1) || status=$?
[[ "$status" == 3 && "$locked" == *'"keyring_locked"'* ]]

export PLAINROOT_CLI_AUTH_SCENARIO=unsafe-name
status=0
unsafe=$("$cli" --json auth github repos fixture 2>&1) || status=$?
[[ "$status" == 4 && "$unsafe" == *'"github_repositories_failed"'* ]]
[[ "$unsafe" != *'fixture/alpha'* ]]
