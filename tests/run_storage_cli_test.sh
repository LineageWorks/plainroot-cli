#!/bin/bash
set -euo pipefail

test_binary=${1:?usage: run_storage_cli_test.sh TEST_BINARY PLAINROOT_CTL}
cli_binary=${2:?usage: run_storage_cli_test.sh TEST_BINARY PLAINROOT_CTL}
dbus-run-session -- "$test_binary" "$cli_binary"
