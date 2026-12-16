#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"

FILE_LIST="${SCRIPT_DIR}/nextwandering-audio-files.txt"
OUTPUT_PAK="${REPO_ROOT}/assets/paks/nextwandering-audio.pak"
MANIFEST_PATH="${SCRIPT_DIR}/output/nextwandering-audio_manifest.json"
PACK_LOG_PATH="${SCRIPT_DIR}/output/nextwandering-audio_pack.log"
PACKAGER_PATH=""
NO_COMPRESS=0
KEEP_STAGE=0

resolve_path() {
    python3 -c 'import os,sys; print(os.path.abspath(sys.argv[1]))' "$1"
}

find_packager() {
    local candidates=(
        "${REPO_ROOT}/out/build/linux/bin/Packager"
        "${REPO_ROOT}/out/build/macos-arm64/bin/Packager"
        "${REPO_ROOT}/out/build/windows/bin/Packager.exe"
    )
    local candidate
    for candidate in "${candidates[@]}"; do
        if [[ -f "${candidate}" ]]; then
            printf '%s\n' "$(resolve_path "${candidate}")"
            return 0
        fi
    done
    echo "Packager binary not found. Build it first, e.g. './gnb.sh build Packager'." >&2
    return 1
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --file-list) FILE_LIST="$2"; shift 2 ;;
        --output-pak) OUTPUT_PAK="$2"; shift 2 ;;
        --manifest) MANIFEST_PATH="$2"; shift 2 ;;
        --pack-log) PACK_LOG_PATH="$2"; shift 2 ;;
        --packager) PACKAGER_PATH="$2"; shift 2 ;;
        --no-compress) NO_COMPRESS=1; shift ;;
        --keep-stage) KEEP_STAGE=1; shift ;;
        *) echo "Unknown argument: $1" >&2; exit 1 ;;
    esac
done

FILE_LIST="$(resolve_path "${FILE_LIST}")"
OUTPUT_PAK="$(resolve_path "${OUTPUT_PAK}")"
MANIFEST_PATH="$(resolve_path "${MANIFEST_PATH}")"
PACK_LOG_PATH="$(resolve_path "${PACK_LOG_PATH}")"
PACKAGER_PATH="${PACKAGER_PATH:+$(resolve_path "${PACKAGER_PATH}")}"
PACKAGER_PATH="${PACKAGER_PATH:-$(find_packager)}"

PACKAGER_BIN_DIR="$(dirname "${PACKAGER_PATH}")"
PACKAGER_RUNTIME_ROOT="$(resolve_path "${PACKAGER_BIN_DIR}/..")"
STAGE_ROOT="${PACKAGER_RUNTIME_ROOT}/nextwandering_audio_pak_stage"

mkdir -p "$(dirname "${OUTPUT_PAK}")" "$(dirname "${MANIFEST_PATH}")" "$(dirname "${PACK_LOG_PATH}")"
rm -rf "${STAGE_ROOT}"
mkdir -p "${STAGE_ROOT}"

PACKED_COUNT=0
stage_file() {
    local rel="$1"
    mkdir -p "$(dirname "${STAGE_ROOT}/${rel}")"
    cp "${REPO_ROOT}/${rel}" "${STAGE_ROOT}/${rel}"
    PACKED_COUNT=$((PACKED_COUNT + 1))
}

while IFS= read -r raw_line || [[ -n "${raw_line}" ]]; do
    line="${raw_line%%#*}"
    line="${line#"${line%%[![:space:]]*}"}"
    line="${line%"${line##*[![:space:]]}"}"
    [[ -z "${line}" ]] && continue
    if [[ "${line}" == */ ]]; then
        dir_abs="${REPO_ROOT}/${line%/}"
        [[ -d "${dir_abs}" ]] || continue
        while IFS= read -r -d '' file_abs; do
            stage_file "${file_abs#"${REPO_ROOT}/"}"
        done < <(find "${dir_abs}" -type f ! -name '.DS_Store' -print0)
    elif [[ -f "${REPO_ROOT}/${line}" ]]; then
        stage_file "${line}"
    fi
done < "${FILE_LIST}"

[[ ${PACKED_COUNT} -gt 0 ]] || { echo "No source files found." >&2; exit 1; }
echo "Staged ${PACKED_COUNT} file(s) into ${STAGE_ROOT}"

PACKAGER_ARGS=("--out" "${OUTPUT_PAK}" "--src" "nextwandering_audio_pak_stage" "--root" "nextwandering_audio_pak_stage" "--manifest" "${MANIFEST_PATH}")
[[ ${NO_COMPRESS} -eq 1 ]] && PACKAGER_ARGS+=("--no-compress")

pushd "${PACKAGER_BIN_DIR}" >/dev/null
"${PACKAGER_PATH}" "${PACKAGER_ARGS[@]}" >"${PACK_LOG_PATH}" 2>&1
popd >/dev/null

[[ ${KEEP_STAGE} -eq 0 ]] && rm -rf "${STAGE_ROOT}"
echo "Generated pak: ${OUTPUT_PAK}"
