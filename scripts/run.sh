#!/usr/bin/env bash
# Run gzcam-app with a configuration file.
#
#   ./scripts/run.sh [binary] [config]

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BIN="${1:-${ROOT}/build-aarch64/gzcam-app}"
CONFIG="${2:-${ROOT}/config/app.ini}"

exec "${BIN}" -c "${CONFIG}"
