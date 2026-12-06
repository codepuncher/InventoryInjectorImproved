#!/usr/bin/env bash
# package.sh — build (optional) and create a distributable zip for NexusMods/mod managers.
# Requires bash 4+ (mapfile), GNU grep (-P), and 7z.
# Auto-build (without --build-dir) requires Linux (uses release-linux preset).
# Git Bash on Windows is supported with --build-dir pointing at an existing build.
#
# Usage: ./scripts/package.sh [--build-dir <dir>] [version]
#   --build-dir  skip cmake build; search <dir> for the DLL instead of build/release-linux
#   version      optional, e.g. 1.0.0 (default: exact vX.Y.Z git tag, else 0.0.0)

set -euo pipefail

BUILD_DIR=''
POSITIONAL=()
while [[ $# -gt 0 ]]; do
    case "${1}" in
        --build-dir)
            if [[ -z "${2:-}" ]]; then
                echo "Error: --build-dir requires a value" >&2
                exit 1
            fi
            BUILD_DIR="${2}"; shift 2 ;;
        --*) echo "Error: unknown option: ${1}" >&2; exit 1 ;;
        *) POSITIONAL+=("${1}"); shift ;;
    esac
done

if [[ ${#POSITIONAL[@]} -gt 1 ]]; then
    echo "Error: unexpected arguments: ${POSITIONAL[*]:1}" >&2
    exit 1
fi

if [[ ! -f "CMakeLists.txt" ]]; then
    echo "Error: must be run from the project root (e.g. ./scripts/package.sh)" >&2
    exit 1
fi

if ! command -v 7z &>/dev/null; then
    echo "Error: 7z is not installed" >&2
    exit 1
fi

if [[ ${#POSITIONAL[@]} -gt 0 ]]; then
    VERSION="${POSITIONAL[0]}"
elif GIT_TAG=$(git describe --tags --exact-match --match 'v[0-9]*' --exclude 'v*-*' 2>/dev/null); then
    VERSION="${GIT_TAG#v}"
else
    VERSION='0.0.0'
fi

if [[ ! "${VERSION}" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[a-zA-Z0-9.-]+)?(\+[a-zA-Z0-9.-]+)?$ ]]; then
    echo "Error: invalid version '${VERSION}', expected X.Y.Z or X.Y.Z-pre or X.Y.Z+build" >&2
    exit 1
fi

if [[ -z "${BUILD_DIR}" ]]; then
    echo "Building..."
    cmake --preset release-linux -DI5_VERSION="${VERSION%%[-+]*}"
    cmake --build --preset release-linux
    BUILD_DIR='build/release-linux'
fi

PROJECT_NAME=$(grep -oP 'PROPERTIES OUTPUT_NAME \K[\w-]+' CMakeLists.txt || true)
if [[ -z "${PROJECT_NAME}" ]]; then
    echo "Error: could not determine DLL name from CMakeLists.txt (OUTPUT_NAME not found)" >&2
    exit 1
fi

mapfile -t DLLS < <(find "${BUILD_DIR}" -maxdepth 2 -type f -name "${PROJECT_NAME}.dll")
if [[ ${#DLLS[@]} -ne 1 ]]; then
    echo "Error: expected exactly 1 DLL in ${BUILD_DIR}, found ${#DLLS[@]}" >&2
    exit 1
fi
DLL="${DLLS[0]}"

ZIP_NAME="dist/${PROJECT_NAME}-${VERSION}.zip"

mkdir -p dist

STAGING_DIR=$(mktemp -d)
trap 'rm -rf "${STAGING_DIR}"' EXIT

mkdir -p "${STAGING_DIR}/SKSE/Plugins"
cp "${DLL}" "${STAGING_DIR}/SKSE/Plugins/"
(cd "${STAGING_DIR}" && 7z a -tzip out.zip SKSE > /dev/null)
mv "${STAGING_DIR}/out.zip" "${ZIP_NAME}"

echo ""
echo "Package: ${ZIP_NAME}"

if [[ -n "${GITHUB_OUTPUT:-}" ]]; then
    echo "zip=${ZIP_NAME}" >> "${GITHUB_OUTPUT}"
fi
