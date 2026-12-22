#!/bin/sh
set -eu

case "$#:${1:-}" in
    2:--capture) T300_IPP_MODE=capture ;;
    2:--usb) T300_IPP_MODE=usb ;;
    *) echo "Usage: sh start_ipp.sh [--capture | --usb] NEW_SPOOL_DIRECTORY" >&2; exit 2 ;;
esac
export T300_IPP_MODE

project_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
build_dir=$(/usr/bin/mktemp -d)
trap 'rm -f "$build_dir/raster_to_t300" "$build_dir/send_usb" "$build_dir/ipp_print_job"; rmdir "$build_dir"' EXIT
/usr/bin/clang -arch arm64 -std=c11 -Wall -Wextra -Werror \
    "$project_dir/raster_to_t300.c" -lcups -o "$build_dir/raster_to_t300"
/usr/bin/install -m 0755 "$project_dir/ipp_print_job.sh" "$build_dir/ipp_print_job"

if [ "$T300_IPP_MODE" = usb ]; then
    if ! usb_dir=$(pkg-config --variable=prefix libusb-1.0) || [ -z "$usb_dir" ]; then
        echo "Install libusb and pkg-config to enable USB output." >&2
        exit 1
    fi
    /usr/bin/clang -arch arm64 -std=c11 -Wall -Wextra -Werror \
        -I"$usb_dir/include/libusb-1.0" -L"$usb_dir/lib" \
        "$project_dir/send_usb.c" -lusb-1.0 -o "$build_dir/send_usb"
fi

(umask 077; mkdir -- "$2")
spool_dir=$(CDPATH='' cd -- "$2" && pwd)
set --
if [ "$T300_IPP_MODE" = capture ]; then
    set -- -k
fi
printf 'IPP printer: ipp://localhost:8631/ipp/print (%s mode)\n' "$T300_IPP_MODE"
/usr/bin/ippeveprinter -n localhost -p 8631 --no-web-forms \
    -a "$project_dir/ipp_printer.conf" -c "$build_dir/ipp_print_job" \
    -d "$spool_dir" "$@" "Brother DCP-T300 ARM64 IPP"
