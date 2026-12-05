#!/bin/bash
set -xeuo pipefail

hdiutil attach CopyQ*.dmg
ls -Rl /Volumes
app_bundle_path=$(echo /Volumes/copyq-*/CopyQ.app)
executable="$app_bundle_path/Contents/MacOS/CopyQ"

echo '--- Verifying bundle signature ---'
codesign --verify --deep --strict "$app_bundle_path"
echo 'OK: Bundle signature is valid.'

# Test the app before deployment.
"$executable" --help
"$executable" --version
"$executable" --info

# Test paths and features.
ls "$("$executable" info plugins)/"
ls "$("$executable" info themes)/"
ls "$("$executable" info translations)/"
test "$("$executable" info has-global-shortcuts)" -eq "1"

# Disable animations for tests
defaults write -g NSAutomaticWindowAnimationsEnabled -bool false
defaults write -g NSWindowResizeTime -float 0.001

# Run tests (retry once on error).
export COPYQ_TESTS_RERUN_FAILED=1
export COPYQ_TESTS_SKIP_COMMAND_EDIT=1
export COPYQ_TESTS_SKIP_CONFIG_MOVE=1
export COPYQ_TESTS_SKIP_DRAG_AND_DROP=1
export COPYQ_TESTS_SKIP_SLOW_CLIPBOARD=1
export COPYQ_TESTS_EXECUTABLE="$executable"
./copyq-tests

# Verify the bundle is self-contained: every @rpath reference resolves to a
# library that is actually present in the Frameworks directory.
echo '--- Checking bundle for unresolved @rpath references ---'
frameworks_dir="$app_bundle_path/Contents/Frameworks"
unresolved=$(
    find "$app_bundle_path" -type f \( -name '*.dylib' -o -perm /111 \) -print0 |
    xargs -0 otool -L 2>/dev/null |
    grep -o '@rpath/[^ ]*' |
    sort -u |
    while read -r ref; do
        rel=${ref#@rpath/}
        if [[ ! -e "$frameworks_dir/$rel" ]]; then
            echo "$ref"
        fi
    done || true
)
if [[ -n "$unresolved" ]]; then
    echo 'ERROR: Unresolved @rpath references in bundle:'
    echo "$unresolved"
    exit 1
fi
echo 'OK: All @rpath references resolve within the bundle.'

# Framework binaries can be extensionless regular files without an execute bit.
echo '--- Checking minimum macOS version ---'
check_minimum_macos() {
    local binary=$1 limit=$2 min_version
    min_version=$(otool -arch "$(uname -m)" -l "$binary" | awk '
        /cmd LC_BUILD_VERSION/ { build=1 }
        build && /minos/ { print $2; build=0 }
        /cmd LC_VERSION_MIN_MACOSX/ { legacy=1 }
        legacy && /version/ { print $2; legacy=0 }
    ')
    if [[ -z "$min_version" ]] || ! awk -v actual="$min_version" -v limit="$limit" 'BEGIN {
        split(actual, a, ".")
        parts = split(limit, b, ".")
        for (i = 1; i <= parts; ++i) {
            if (a[i]+0 != b[i]+0) exit (a[i]+0 > b[i]+0)
        }
    }'; then
        echo "ERROR: $binary requires macOS ${min_version:-unknown} (package target $limit)"
        return 1
    fi
}

if [[ -n "${COPYQ_MINIMUM_MACOS:-}" ]]; then
    while IFS= read -r -d '' binary; do
        if [[ $(file -b "$binary") == *Mach-O* ]]; then
            check_minimum_macos "$binary" "$COPYQ_MINIMUM_MACOS.0"
        fi
    done < <(find "$app_bundle_path/Contents" -type f -print0)
else
    check_minimum_macos "$executable" 13
fi
echo 'OK: Minimum macOS version is acceptable.'
