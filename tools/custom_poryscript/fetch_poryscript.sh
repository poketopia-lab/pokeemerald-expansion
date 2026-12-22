#!/usr/bin/env bash
# Download and verify the pinned Linux Poryscript CLI binary into tools/custom_poryscript/poryscript.
#
# Usage:
#   bash tools/custom_poryscript/fetch_poryscript.sh [--force]
#
# Exit codes:
#   0: Pinned binary already present or downloaded and SHA-256 verified.
#   1: Download, checksum verification, or extraction failed.

set -euo pipefail

readonly PORYSCRIPT_VERSION="3.6.1"
readonly PORYSCRIPT_URL="https://github.com/huderlem/poryscript/releases/download/${PORYSCRIPT_VERSION}/poryscript-linux.zip"
readonly PORYSCRIPT_ZIP_SHA256="249f9adeb3b6d7f2e33347c1d0bce5f3ff8fb06e914c75b81d08187f8404c4ff"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TARGET_BIN="${SCRIPT_DIR}/poryscript"
FORCE="${1:-}"

# Skip download when the pinned version is already installed unless --force is passed.
if [[ "${FORCE}" != "--force" && -x "${TARGET_BIN}" ]]; then
    INSTALLED_VER="$("${TARGET_BIN}" -v 2>/dev/null || true)"
    if [[ "${INSTALLED_VER}" == "${PORYSCRIPT_VERSION}" ]]; then
        echo "poryscript ${PORYSCRIPT_VERSION} already installed at ${TARGET_BIN}"
        exit 0
    fi
fi

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "${TMP_DIR}"' EXIT

ZIP_PATH="${TMP_DIR}/poryscript-linux.zip"
echo "Downloading poryscript ${PORYSCRIPT_VERSION}..."
curl -fsSL -o "${ZIP_PATH}" "${PORYSCRIPT_URL}"

ACTUAL_SHA256="$(sha256sum "${ZIP_PATH}" | awk '{print $1}')"
if [[ "${ACTUAL_SHA256}" != "${PORYSCRIPT_ZIP_SHA256}" ]]; then
    echo "ERROR: SHA-256 mismatch for ${PORYSCRIPT_URL}" >&2
    echo "  expected: ${PORYSCRIPT_ZIP_SHA256}" >&2
    echo "  actual:   ${ACTUAL_SHA256}" >&2
    exit 1
fi

unzip -qo "${ZIP_PATH}" "poryscript-linux/poryscript" -d "${TMP_DIR}"
install -m 0755 "${TMP_DIR}/poryscript-linux/poryscript" "${TARGET_BIN}"
echo "Installed poryscript $("${TARGET_BIN}" -v) to ${TARGET_BIN}"
