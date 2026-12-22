#!/bin/sh
set -eu
export LC_ALL=C

project_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
source_queue=Brother_DCP_T300
queue=Brother_DCP_T300_ARM64
filter_dir=/Library/Printers/DCP-T300-ARM64
case "$#:${1:-}" in
    0:) update=false ;;
    1:--update) update=true ;;
    *) echo "Usage: sh install_queue.sh [--update]" >&2; exit 2 ;;
esac

if ! devices=$(/usr/bin/lpstat -v); then
    echo "Could not read the local CUPS queues. Run this from Terminal on the Mac." >&2
    exit 1
fi
uri=$(printf '%s\n' "$devices" | /usr/bin/sed -n "s|^device for $source_queue: ||p")
case "$uri" in
    usb://Brother/DCP-T300|usb://Brother/DCP-T300\?*) ;;
    *)
        echo "Could not find a DCP-T300 USB connection on the queue $source_queue." >&2
        exit 1
        ;;
esac

current_uri=$(printf '%s\n' "$devices" | /usr/bin/sed -n "s|^device for $queue: ||p")
if [ -n "$current_uri" ]; then
    if [ "$update" != true ]; then
        echo "The queue $queue already exists. Use --update to refresh it." >&2
        exit 1
    fi
    if [ "$current_uri" != "$uri" ]; then
        echo "The ARM64 queue is assigned to a different device." >&2
        exit 1
    fi
fi

build_dir=$(/usr/bin/mktemp -d)
trap 'rm -rf "$build_dir"' EXIT
/usr/bin/clang -arch arm64 -std=c11 -Wall -Wextra -Werror \
    "$project_dir/raster_to_t300.c" -lcups -o "$build_dir/raster_to_t300"
/usr/bin/clang -arch arm64 -std=c11 -Wall -Wextra -Werror \
    "$project_dir/command_to_t300.c" -lcups -o "$build_dir/command_to_t300"
app_name="DCP-T300 Utility.app"
/bin/sh "$project_dir/build_utility.sh" "$build_dir/$app_name"
/usr/bin/sudo /usr/bin/install -d -o root -g wheel -m 0755 "$filter_dir"
/usr/bin/sudo /usr/bin/install -o root -g wheel -m 0755 \
    "$build_dir/raster_to_t300" "$build_dir/command_to_t300" "$filter_dir/"
/usr/bin/sudo /usr/bin/ditto "$build_dir/$app_name" "$filter_dir/$app_name"
/usr/bin/sudo /usr/sbin/chown -R root:wheel "$filter_dir/$app_name"
/usr/bin/sudo /usr/sbin/lpadmin -p "$queue" -E -v "$uri" \
    -D "Brother DCP-T300 ARM64" -i "$project_dir/DCP-T300-ARM64.ppd" \
    -o printer-is-shared=false
echo "Brother DCP-T300 ARM64 is ready to select in the macOS print dialog."
