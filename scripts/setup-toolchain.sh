#!/bin/bash
# Fetch the iOS 10.3 SDK outside the repo and make it usable with current Xcode.
# Modern ld treats the SDK's v2 .tbd files as *simulator* stubs because they list
# i386/x86_64, so those archs are stripped from the local copy.
set -euo pipefail
TC="${PR_TOOLCHAIN:-$HOME/Developer/pocketreceiver-toolchain}"
SDK="$TC/iPhoneOS10.3.sdk"
command -v ldid >/dev/null || { echo "need ldid: brew install ldid-procursus" >&2; exit 1; }
if [ ! -d "$SDK" ]; then
  mkdir -p "$TC"; tmp="$(mktemp -d)"
  git clone -q --depth 1 --filter=blob:none --sparse https://github.com/theos/sdks "$tmp/sdks"
  git -C "$tmp/sdks" sparse-checkout set iPhoneOS10.3.sdk
  mv "$tmp/sdks/iPhoneOS10.3.sdk" "$SDK"; rm -rf "$tmp"
fi
find "$SDK" -name '*.tbd' -type f -print0 | xargs -0 perl -0pi -e 's/, i386, x86_64//g'
echo "SDK ready: $SDK"
