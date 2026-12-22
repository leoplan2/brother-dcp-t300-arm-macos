#!/bin/sh
set -eu

if [ "$#" -ne 1 ]; then
    echo "ERROR: Expected one IPP spool file" >&2
    exit 1
fi
case "${CONTENT_TYPE:-}" in
    image/pwg-raster|image/urf) ;;
    *) echo "ERROR: Expected PWG Raster or Apple Raster" >&2; exit 1 ;;
esac
if [ "${IPP_COPIES:-1}" != 1 ] || [ "${IPP_SIDES:-one-sided}" != one-sided ]; then
    echo "ERROR: Only one single-sided copy is supported" >&2
    exit 1
fi

bin_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
if [ "${T300_IPP_MODE:-capture}" = capture ]; then
    exec "$bin_dir/raster_to_t300" --full-page-raster < "$1"
fi

job=$(/usr/bin/mktemp "$bin_dir/print-job.XXXXXX")
trap 'rm -f "$job"' EXIT
"$bin_dir/raster_to_t300" --full-page-raster < "$1" > "$job"
"$bin_dir/send_usb" "$job"
