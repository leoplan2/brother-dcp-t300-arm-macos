#!/bin/sh
set -eu

if [ "$#" -ne 1 ] || [ -e "$1" ]; then
    echo "Usage: sh build_utility.sh NEW_APP_BUNDLE" >&2
    exit 2
fi

project_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
bundle=$1
cache=$(/usr/bin/mktemp -d)
trap 'rm -rf "$cache"' EXIT
/usr/bin/install -d "$bundle/Contents/MacOS" "$bundle/Contents/Resources"
/usr/bin/swiftc -target arm64-apple-macosx14.0 -swift-version 5 -parse-as-library \
    -module-cache-path "$cache" "$project_dir/PrinterUtility.swift" \
    -o "$bundle/Contents/MacOS/PrinterUtility"
/usr/bin/install -m 0644 "$project_dir/PrinterUtility-Info.plist" "$bundle/Contents/Info.plist"
/usr/bin/install -m 0644 "$project_dir/maintenance.sh" "$project_dir/ink_levels.test" \
    "$bundle/Contents/Resources/"
/usr/bin/codesign --force --sign - "$bundle"
