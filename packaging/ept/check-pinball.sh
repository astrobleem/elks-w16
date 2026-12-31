#!/bin/sh
# Build the exact EPT package layout, then gate each build on native gameplay.
set -eu
: "${TOPDIR:?source the configured ELKS env.sh first}"
: "${W16_PINBALL_TEST_IMAGE:?set a disposable real-mode Minix ELKS boot image}"
: "${W16_PINBALL_MW_ARCHIVE:?set the pinned Microwindows tarball}"
: "${W16_PINBALL_EXE:?set the pinned distributed Pinball EXE}"
: "${W16_PINBALL_TEST_OUTPUT:?set a fresh output directory for native receipts}"
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
cd "$ROOT"
for profile in full lean small; do
    ovl=4
    test "$profile" != full || ovl=0
    pinball_exe=$W16_PINBALL_EXE
    # Gate the actual released Lean game; retain the older pinned legacy
    # input for developer profiles in the same regression matrix.
    if [ "$profile" = lean ]; then
        pinball_exe=${W16_PINBALL_LEAN_EXE:-$W16_PINBALL_EXE}
    fi
    W16_PROFILE="$profile" W16_NATIVE_OVL="$ovl" \
        sh packaging/ept/build-cga.sh "$W16_PINBALL_MW_ARCHIVE" "$pinball_exe"
    set -- --profile "$profile" --files build/ept-cga/files \
        --carrier "$W16_PINBALL_TEST_IMAGE" --mfs "${W16_PINBALL_MFS:-$TOPDIR/elks/tools/bin/mfs}" \
        --qemu "${W16_PINBALL_QEMU:-qemu-system-i386}" --output "$W16_PINBALL_TEST_OUTPUT" \
        --normal-mem "${W16_PINBALL_NORMAL_MEM:-638}" --low-mem "${W16_PINBALL_LOW_MEM:-598}"
    if test -n "${W16_PINBALL_BIOS_DIR:-}"; then
        set -- "$@" --bios-dir "$W16_PINBALL_BIOS_DIR"
    fi
    python3 tests/pinball-native.py "$@"
done
