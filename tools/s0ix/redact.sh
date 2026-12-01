#!/usr/bin/env bash
# redact.sh — sanitize serial numbers, UUIDs, MAC addresses and local usernames
# from collected s0ix / wake diagnostics reports before uploading to issues/PRs.
set -euo pipefail

FILE="${1:-}"
[ -n "$FILE" ] && [ -f "$FILE" ] || { echo "Usage: $0 <report.txt>" >&2; exit 1; }

USER_NAME="${SUDO_USER:-${USER:-user}}"
perl -i.bak -pe "
  s/\bC02[A-Z0-9]{9,14}\b/<REDACTED_SN>/g;
  s/\b[0-9A-Fa-f]{8}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{12}\b/<REDACTED_UUID>/g;
  s/\b([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}\b/<REDACTED_MAC>/g;
  s/\b\Q${USER_NAME}\E\b/<user>/g;
" "$FILE"
rm -f "${FILE}.bak"
