#!/bin/sh
# Use the same v3 preflight and checked converter as the installer.
set -eu
exec python3 "$(dirname "$0")/../tools/flash_freslest.py" "${1:?Specify the serial port}" --wad-only "${2:?Specify an owned matching WAD}"
