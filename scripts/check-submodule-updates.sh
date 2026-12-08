#!/usr/bin/env bash
# check-submodule-updates.sh: print a markdown list of CommonLibSSE-NG and vcpkg releases
# newer than the pinned submodules, or nothing when both are current.
#
# Usage: ./scripts/check-submodule-updates.sh

set -euo pipefail

if [[ ! -f "CMakeLists.txt" ]]; then
    echo "Error: must be run from the project root (e.g. ./scripts/check-submodule-updates.sh)" >&2
    exit 1
fi

release_tags() {
    git ls-remote --tags "${1}" | PATTERN="${2}" awk '
        {
            TAG = $2
            sub("refs/tags/", "", TAG)
            PEELED = sub(/\^\{\}$/, "", TAG)
            if (TAG !~ ENVIRON["PATTERN"]) next
            if (PEELED || !(TAG in COMMIT)) COMMIT[TAG] = $1
        }
        END { for (TAG in COMMIT) print TAG, COMMIT[TAG] }
    ' | sort -V
}

check() {
    local NAME="${1}" SUBMODULE="${2}" REPO="${3}" PATTERN="${4}"
    local TAGS PINNED CURRENT LATEST LATEST_COMMIT STATUS
    TAGS=$(release_tags "https://github.com/${REPO}.git" "${PATTERN}")
    if [[ -z "${TAGS}" ]]; then
        echo "Error: no release tags found for ${NAME}" >&2
        exit 1
    fi
    PINNED=$(git ls-tree HEAD "${SUBMODULE}" | awk '{ print $3 }')
    read -r LATEST LATEST_COMMIT <<<"$(tail -1 <<<"${TAGS}")"
    STATUS=$(gh api "repos/${REPO}/compare/${PINNED}...${LATEST_COMMIT}" --jq '.status')
    if [[ "${STATUS}" != 'ahead' ]]; then
        return
    fi
    CURRENT=$(awk -v COMMIT="${PINNED}" '$2 == COMMIT { print $1 }' <<<"${TAGS}" | tail -1)
    CURRENT="${CURRENT:-${PINNED:0:7}}"
    printf -- '- %s %s to %s ([changes](https://github.com/%s/compare/%s...%s))\n' \
        "${NAME}" "${CURRENT}" "${LATEST}" "${REPO}" "${CURRENT}" "${LATEST}"
}

check 'CommonLibSSE-NG' 'lib/commonlibsse-ng' 'alandtse/CommonLibSSE-NG' '^v[0-9]+\.[0-9]+\.[0-9]+$'
check 'vcpkg' 'lib/vcpkg' 'microsoft/vcpkg' '^[0-9]{4}\.[0-9]{2}\.[0-9]{2}$'
