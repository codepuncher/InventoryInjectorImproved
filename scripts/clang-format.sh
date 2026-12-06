#!/usr/bin/env bash
set -euo pipefail

VERSION_FILE="$(dirname "${BASH_SOURCE[0]}")/../.clang-format-version"
REQUIRED_MAJOR=$(tr -d '[:space:]' 2>/dev/null <"${VERSION_FILE}" || true)
if [[ ! "${REQUIRED_MAJOR}" =~ ^[0-9]+$ ]]; then
    echo 'error: .clang-format-version must hold a clang-format major version' >&2
    exit 1
fi

FMT=''
for CANDIDATE in "clang-format-${REQUIRED_MAJOR}" clang-format; do
    if command -v "${CANDIDATE}" &>/dev/null; then
        FMT="${CANDIDATE}"
        break
    fi
done
if [[ -z "${FMT}" ]]; then
    echo "error: clang-format ${REQUIRED_MAJOR} not found" >&2
    exit 1
fi

MAJOR=$("${FMT}" --version 2>/dev/null | sed -nE 's/.*version ([0-9]+).*/\1/p' | head -n1 || true)
if [[ -z "${MAJOR}" ]]; then
    echo "error: could not read the version of ${FMT}" >&2
    exit 1
fi
if [[ "${MAJOR}" != "${REQUIRED_MAJOR}" ]]; then
    echo "error: ${FMT} is v${MAJOR}; .clang-format-version requires v${REQUIRED_MAJOR}" >&2
    exit 1
fi

exec "${FMT}" "${@}"
