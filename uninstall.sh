#!/bin/sh
set -eu
export LC_ALL=C

queue=Brother_DCP_T300_ARM64
filter_dir=/Library/Printers/DCP-T300-ARM64
case "$#:${1:-}" in
    0:) ;;
    *) echo "Usage: sh uninstall.sh" >&2; exit 2 ;;
esac

if ! devices=$(/usr/bin/lpstat -v); then
    echo "Could not read the local CUPS queues. Run this from Terminal on the Mac." >&2
    exit 1
fi

removed=false
if printf '%s\n' "$devices" | /usr/bin/awk -v prefix="device for $queue: " '
    index($0, prefix) == 1 { found = 1 }
    END { exit found ? 0 : 1 }
'; then
    /usr/bin/sudo /usr/sbin/lpadmin -x "$queue"
    echo "Removed the CUPS queue $queue."
    removed=true
fi

if [ -e "$filter_dir" ] || [ -L "$filter_dir" ]; then
    /usr/bin/sudo /bin/rm -rf "$filter_dir"
    echo "Removed $filter_dir."
    removed=true
fi

for ppd in "/etc/cups/ppd/${queue}.ppd" "/etc/cups/ppd/${queue}.ppd.O"; do
    if [ -e "$ppd" ] || [ -L "$ppd" ]; then
        /usr/bin/sudo /bin/rm -f "$ppd"
        echo "Removed $ppd."
        removed=true
    fi
done

if [ "$removed" != true ]; then
    echo "The Brother DCP-T300 ARM64 driver is not installed."
else
    echo "The original Brother driver and queues were not changed."
fi
