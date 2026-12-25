#!/bin/sh
# Apply after both the raw-keyboard and optional mouse backend patches.
set -eu
: "${ROOT:?}" "${MWDIR:?}"
# If already applied, normalize in reverse order because the safe socket
# cleanup changes the context of the earlier output-only patch.
for p in nanox-startup-socket.patch nanox-tandy-startup-output.patch; do
    if patch --fuzz=0 --force --reverse --dry-run -d "$MWDIR" -p1 < "$ROOT/patches/$p" >/dev/null 2>&1; then
        patch --fuzz=0 --batch --reverse -d "$MWDIR" -p1 < "$ROOT/patches/$p"
    fi
done
for p in nanox-tandy-startup-output.patch nanox-startup-socket.patch; do
    patch --fuzz=0 --batch --forward -d "$MWDIR" -p1 < "$ROOT/patches/$p"
done
