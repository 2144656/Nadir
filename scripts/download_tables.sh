#!/usr/bin/env bash
# Download and verify prebuilt binary table packs from GitHub Releases.
#
# Usage:
#   ./scripts/download_tables.sh                        # Unbounded 3p-5p tables (default)
#   ./scripts/download_tables.sh --rule50               # Unbounded + 50-move rule overlays
#   ./scripts/download_tables.sh --all                  # Unbounded + rule50 + 6p KRRvKRR demo
#   ./scripts/download_tables.sh --dir /path/to/tables  # Custom destination directory

set -euo pipefail

# Repository coordinates
REPO="${NADIR_REPO:-2144656/nadir}"
TAG="${NADIR_TAG:-v0.1.0}"
DEST_DIR="tables"
WANT_R50=0
WANT_6P=0

while [[ $# -gt 0 ]]; do
    case "$1" in
        --rule50)   WANT_R50=1; shift ;;
        --6p-demo)  WANT_6P=1; shift ;;
        --all)      WANT_R50=1; WANT_6P=1; shift ;;
        --dir)      DEST_DIR="$2"; shift 2 ;;
        --repo)     REPO="$2"; shift 2 ;;
        --tag)      TAG="$2"; shift 2 ;;
        -h|--help)
            sed -n '2,9p' "$0" | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            exit 1
            ;;
    esac
done

BASE_URL="https://github.com/${REPO}/releases/download/${TAG}"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

fetch() {
    local url="$1" out="$2"
    if command -v curl >/dev/null 2>&1; then
        curl -fL --progress-bar "$url" -o "$out"
    elif command -v wget >/dev/null 2>&1; then
        wget -q --show-progress "$url" -O "$out"
    else
        echo "Error: neither curl nor wget is installed." >&2
        exit 1
    fi
}

verify_sha256() {
    local file="$1" sums="$2"
    local bn
    bn="$(basename "$file")"
    local expected
    expected="$(awk -v f="$bn" '$2 == f || $2 == ("*" f) { print $1; exit }' "$sums")"
    if [[ -z "$expected" ]]; then
        echo "Warning: $bn not listed in SHA256SUMS (skipping checksum verification)" >&2
        return 0
    fi
    local actual
    if command -v sha256sum >/dev/null 2>&1; then
        actual="$(sha256sum "$file" | awk '{print $1}')"
    elif command -v shasum >/dev/null 2>&1; then
        actual="$(shasum -a 256 "$file" | awk '{print $1}')"
    else
        echo "Warning: sha256sum/shasum not found (skipping checksum verification)" >&2
        return 0
    fi
    if [[ "$actual" != "$expected" ]]; then
        echo "ERROR: SHA256 mismatch for $bn!" >&2
        echo "  expected: $expected" >&2
        echo "  actual  : $actual" >&2
        exit 1
    fi
    echo "  SHA256 OK: $bn"
}

mkdir -p "$DEST_DIR"
echo "Downloading SHA256SUMS from ${BASE_URL}..."
fetch "${BASE_URL}/SHA256SUMS" "${TMP_DIR}/SHA256SUMS"

PACKS=("tables-345p-unbounded.tar.xz")
[[ "$WANT_R50" -eq 1 ]] && PACKS+=("tables-5p-rule50-overlay.tar.xz")
[[ "$WANT_6P"  -eq 1 ]] && PACKS+=("krrvkrr-6p-demo.tar.xz")

for pack in "${PACKS[@]}"; do
    echo "Downloading ${pack}..."
    fetch "${BASE_URL}/${pack}" "${TMP_DIR}/${pack}"
    verify_sha256 "${TMP_DIR}/${pack}" "${TMP_DIR}/SHA256SUMS"
    echo "Extracting ${pack} into ${DEST_DIR}/..."
    tar -xf "${TMP_DIR}/${pack}" -C "$DEST_DIR"
done

echo "Done! Tables installed in ${DEST_DIR}/."
