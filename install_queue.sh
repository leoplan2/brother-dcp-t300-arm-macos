#!/bin/sh
set -eu
export LC_ALL=C

project_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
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
current_uri=$(printf '%s\n' "$devices" | /usr/bin/sed -n "s|^device for $queue: ||p")
if [ -n "$current_uri" ]; then
    if [ "$update" != true ]; then
        echo "The queue $queue already exists. Use --update to refresh it." >&2
        exit 1
    fi
    case "$current_uri" in
        usb://Brother/DCP-T300|usb://Brother/DCP-T300\?*) ;;
        *)
            echo "The ARM64 queue is assigned to a different device." >&2
            exit 1
            ;;
    esac
fi

# Ask CUPS for attached USB printers first; fall back to IOKit when the
# USB backend does not list devices.
detect_cups_uris() {
    /usr/sbin/lpinfo -v 2>/dev/null | /usr/bin/awk '
        $2 ~ /^usb:\/\/Brother\/DCP-T300([?].*)?$/ { print $2 }
    '
}

detect_ioreg_uris() {
    /usr/sbin/ioreg -p IOUSB -l -w 0 2>/dev/null | /usr/bin/awk '
        function reset() {
            vendor = ""; product = ""; serial = ""
        }
        function emit() {
            if (vendor == 1273 && product == 915) {
                if (serial ~ /^[A-Za-z0-9._~+-]+$/) {
                    print "usb://Brother/DCP-T300?serial=" serial
                } else {
                    print "usb://Brother/DCP-T300"
                }
            }
        }
        /\+-o / {
            if (active) emit()
            reset()
            active = ($0 ~ /<class IOUSB(Host)?Device[,>]/)
            next
        }
        !active { next }
        /"idVendor"[ \t]*=[ \t]*[0-9]+/ {
            line = $0
            sub(/^.*"idVendor"[ \t]*=[ \t]*/, "", line)
            vendor = line + 0
            next
        }
        /"idProduct"[ \t]*=[ \t]*[0-9]+/ {
            line = $0
            sub(/^.*"idProduct"[ \t]*=[ \t]*/, "", line)
            product = line + 0
            next
        }
        /"USB Serial Number"[ \t]*=[ \t]*"/ {
            line = $0
            sub(/^.*"USB Serial Number"[ \t]*=[ \t]*"/, "", line)
            sub(/".*$/, "", line)
            serial = line
            next
        }
        /"kUSBSerialNumberString"[ \t]*=[ \t]*"/ {
            line = $0
            sub(/^.*"kUSBSerialNumberString"[ \t]*=[ \t]*"/, "", line)
            sub(/".*$/, "", line)
            serial = line
        }
        END {
            if (active) emit()
        }
    '
}

detected=$(detect_cups_uris | /usr/bin/sort -u)
if [ -z "$detected" ]; then
    detected=$(detect_ioreg_uris | /usr/bin/sort -u)
fi

if [ -n "$current_uri" ]; then
    if [ -n "$detected" ]; then
        matched=$(printf '%s\n' "$detected" | /usr/bin/awk -v want="$current_uri" '
            $0 == want { found = 1 }
            END { print found ? 1 : 0 }
        ')
        if [ "$matched" != 1 ]; then
            echo "The ARM64 queue is assigned to a different device." >&2
            exit 1
        fi
    fi
    uri=$current_uri
else
    case "$detected" in
        "")
            echo "Could not find a Brother DCP-T300 connected over USB. Check that the printer is on and connected." >&2
            exit 1
            ;;
    esac
    count=$(printf '%s\n' "$detected" | /usr/bin/awk 'END { print NR }')
    if [ "$count" -ne 1 ]; then
        echo "Found multiple Brother DCP-T300 USB connections. Disconnect all but one and try again." >&2
        exit 1
    fi
    uri=$detected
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
