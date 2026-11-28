#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-2.1-or-later
set -euo pipefail

if [ "$#" -lt 1 ] || [ "${1:-}" = "-h" ] || [ "${1:-}" = "--help" ]; then
    cat <<'EOF'
Usage: integrate-libfprint.sh <path-to-libfprint-source-tree>

Copies the BCM5880 driver sources into <libfprint>/libfprint/drivers/bcm5880/
and updates the driver list instructions so you can build upstream libfprint
with -Ddrivers=bcm5880 (or -Ddrivers=all).
EOF
    exit 0
fi

LIBFPRINT_DIR="$1"
REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TARGET_DIR="${LIBFPRINT_DIR}/libfprint/drivers/bcm5880"

if [ ! -d "${LIBFPRINT_DIR}/libfprint/drivers" ]; then
    echo "error: ${LIBFPRINT_DIR}/libfprint/drivers not found" >&2
    exit 1
fi

mkdir -p "${TARGET_DIR}"

cp "${REPO_ROOT}/src/core/bcm5880_types.h" "${TARGET_DIR}/"
cp "${REPO_ROOT}/src/core/bcm5880_proto.h" "${TARGET_DIR}/"
cp "${REPO_ROOT}/src/core/bcm5880_proto.c" "${TARGET_DIR}/"
cp "${REPO_ROOT}/src/core/bcm5880_state.h" "${TARGET_DIR}/"
cp "${REPO_ROOT}/src/core/bcm5880_state.c" "${TARGET_DIR}/"
cp "${REPO_ROOT}/src/shell/fpi_bcm5880_shim.h" "${TARGET_DIR}/"
cp "${REPO_ROOT}/src/shell/bcm5880_driver.h" "${TARGET_DIR}/"
cp "${REPO_ROOT}/src/shell/bcm5880_driver.c" "${TARGET_DIR}/"
cp "${REPO_ROOT}/packaging/libfprint/meson.build" "${TARGET_DIR}/meson.build"

# Rewrite relative ../core/ includes to local directory when flat-copied into libfprint
sed -i 's|#include "../core/|#include "|g' "${TARGET_DIR}/bcm5880_driver.h" "${TARGET_DIR}/bcm5880_driver.c"

cat <<EOF
Copied BCM5880 driver files into: ${TARGET_DIR}

Next steps inside ${LIBFPRINT_DIR}:
  1. Add 'bcm5880' to the driver list in meson.build and libfprint/meson.build:
       'bcm5880': [
           'drivers/bcm5880/bcm5880_proto.c',
           'drivers/bcm5880/bcm5880_state.c',
           'drivers/bcm5880/bcm5880_driver.c',
       ],
  2. Pass -DHAVE_LIBFPRINT_INTERNAL via driver c_args (or add it to libfprint/meson.build).
  3. Configure & build:
       meson setup build -Ddrivers=bcm5880
       ninja -C build
EOF
