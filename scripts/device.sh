#!/bin/bash
# USB helpers. No SSH needed: install and launch go through lockdown.
# IDEVICEINSTALLER may point at any ideviceinstaller build.
set -euo pipefail
cd "$(dirname "$0")/.."
[ -f private/env ] && . private/env      # untracked, machine-specific
II="${IDEVICEINSTALLER:-$(command -v ideviceinstaller || true)}"
case "${1:-}" in
  install)   [ -n "$II" ] || { echo "set IDEVICEINSTALLER" >&2; exit 1; }; "$II" install "$2" ;;
  uninstall) "$II" uninstall "$2" ;;
  run)       idevicedebug --detach run "$2" ;;   # needs the 10.3 developer image mounted
  tunnel)    exec iproxy "${2:-7790}:${2:-7790}" ;;
  *) echo "usage: device.sh install IPA | uninstall ID | run ID | tunnel [port]"; exit 1 ;;
esac
