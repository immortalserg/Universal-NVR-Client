#!/usr/bin/env bash
# Read-only diagnostic: no credentials, network requests or library execution.
set -euo pipefail
root="${1:-$HOME/programm/tenda-p2p}"
if [[ ! -d "$root" ]]; then
    printf 'Directory not found: %s\n' "$root" >&2
    exit 2
fi
printf 'Host architecture: %s\n' "$(uname -m)"
printf '\nNative SDK candidates (architecture only):\n'
find "$root" -type f \( -iname '*xnet*.so*' -o -iname '*xp2p*.so*' -o -iname '*xp2p*.a' -o -iname '*linkvisual*.so*' \) -print0 |
while IFS= read -r -d '' lib; do
    file -- "$lib"
    if command -v readelf >/dev/null; then
        readelf -h "$lib" 2>/dev/null | grep -E 'Class:|Machine:' || true
        readelf -Ws "$lib" 2>/dev/null | awk '$NF ~ /^(XP2P_|xp2p_|xnet_|lv_)/ {print $NF}' | sort -u | head -n 40 || true
    fi
done
printf '\nBackend references (filenames only, no source contents):\n'
for pattern in 'delegateHttpFlv|postCommandRequestSync|XP2P.startService' 'LinkVisual|linkvisual|lv_stream' 'xp2p_info|productId|deviceName'; do
    printf '\nPattern: %s\n' "$pattern"
    grep -rilE --include='*.java' --include='*.kt' --include='*.smali' "$pattern" "$root" 2>/dev/null | head -n 30 || true
done
printf '\nPresence of a backend does not prove which backend a particular UID uses.\n'
