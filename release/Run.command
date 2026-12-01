#!/bin/bash
set -eu
cd "$(dirname "$0")"
kit="$(pwd -P)"
action="${1:-install}"
if [ "$action" != prepare ] && [ "$action" != check ] && [ "$(id -u)" -ne 0 ]; then
    exec /usr/bin/sudo /bin/bash "$kit/Run.command" "$@"
fi
[ "$(uname -s)" = Darwin ] || { echo "Run this script on macOS."; exit 1; }
[ "$(uname -m)" = x86_64 ] || [ "$action" = prepare ] || { echo "Requires Intel 285H."; exit 1; }
tmp="$(/usr/bin/mktemp -d /private/tmp/thinkbook21tk.XXXXXXXX)"
trap '/bin/rm -rf "$tmp"' EXIT
expected=f76a921e71e9c8954cccd00f176b7083041527b3b4223670d05bbb2f51209d3f
actual="$(/usr/bin/shasum -a 256 Payload/python.tgz | /usr/bin/cut -d ' ' -f 1)"
[ "$actual" = "$expected" ] || { echo "Bundled Python checksum mismatch."; exit 1; }
/usr/bin/tar -xzf Payload/python.tgz -C "$tmp"
if [ "$action" = prepare ]; then
    "$tmp/python/bin/python3" -IB Tools/prepare.py
else
    "$tmp/python/bin/python3" -IB Tools/install.py "$@"
fi
