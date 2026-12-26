#!/bin/bash
# Is the version in src/core/version.h a new one? Used by .github/workflows.
#   tools/version.sh           for master
#   tools/version.sh <commit>  for a pull request into that commit: one that changes the mod has to bring a new version
set -euo pipefail

version=$(sed -nE 's/^#define MODSTORE_VERSION "([0-9]+(\.[0-9]+)+)".*/\1/p' src/core/version.h)
[ -n "$version" ] || { echo "::error::No version in src/core/version.h"; exit 1; }
tags=$(git ls-remote --tags origin 'v*' | sed -nE 's|.*refs/tags/v([0-9.]+)$|\1|p' | sort -V)
last=$(tail -n 1 <<< "$tags")

new=true
if grep -qxF "$version" <<< "$tags"; then
    new=false
elif [ "$(printf '%s\n' "$last" "$version" | sort -V | tail -n 1)" != "$version" ]; then
    echo "::error::$version is older than $last, which is out already"; exit 1
else
    for language in en pt; do
        [ -s "release-notes/$version.$language.txt" ] || { echo "::error::release-notes/$version.$language.txt is missing"; exit 1; }
    done
fi

if [ $# -gt 0 ] && [ $new = false ]; then
    changed=$(git diff --name-only "$1...HEAD" -- src third_party CMakeLists.txt THIRD-PARTY.md)
    if [ -n "$changed" ]; then
        echo "::error::This changes the mod, but $version is out already. Raise the version in src/core/version.h and write its release notes"
        echo "$changed"; exit 1
    fi
fi

$new && echo "$version will be released" || echo "$version is out already: nothing to release"
if [ -n "${GITHUB_OUTPUT:-}" ]; then printf 'version=%s\nnew=%s\n' "$version" "$new" >> "$GITHUB_OUTPUT"; fi
