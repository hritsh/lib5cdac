#!/bin/bash
# Third-party sources are fetched at pinned commits, never committed here.
set -euo pipefail
cd "$(dirname "$0")/.."; mkdir -p third_party
get() { # name url commit
  if [ ! -d "third_party/$1/.git" ]; then git clone -q --filter=blob:none "$2" "third_party/$1"; fi
  git -C "third_party/$1" checkout -q -f "$3"
  for p in patches/"$1"-*.patch; do [ -e "$p" ] && git -C "third_party/$1" apply "../../$p" && echo "  applied $p"; done
  echo "$1 @ $3"
}
get airfloat https://github.com/trenskow/AirFloat e15eb2a       # BSD-2-Clause
get btstack  https://github.com/bluekitchen/btstack 8084741     # non-commercial, see LICENSE there
