#!/bin/bash
# Root shell on the phone over USB: phone.sh CMD... | phone.sh --put FILE REMOTE
# Uses private/ssh_config (host alias "5c") and an iproxy tunnel on port 2222.
set -euo pipefail
cd "$(dirname "$0")/.."
nc -z 127.0.0.1 2222 2>/dev/null || { nohup iproxy 2222:22 7790:7790 >/dev/null 2>&1 & sleep 1; }
S=(ssh -F private/ssh_config -o ConnectTimeout=10 -o BatchMode=yes 5c)
if [ "${1:-}" = --put ]; then "${S[@]}" "cat > '$3.new' && chmod 755 '$3.new' && mv '$3.new' '$3'" < "$2"; else "${S[@]}" "$@"; fi
