#!/bin/sh
set -eu

case "$#:${1:-}" in
    1:clean) command=Clean; title="DCP-T300 head cleaning" ;;
    1:nozzle-check) command=PrintSelfTestPage; title="DCP-T300 nozzle check" ;;
    1:ink|1:ink-xml|1:ink-reference|1:ink-reference-status|2:ink-reference-status)
        command=ReportLevels; title="DCP-T300 ink levels" ;;
    *) echo "Usage: sh maintenance.sh {clean|nozzle-check|ink|ink-reference|ink-reference-status [JOB_ID]}" >&2; exit 2 ;;
esac

queue=Brother_DCP_T300_ARM64
case "$1" in
    ink-reference|ink-reference-status) queue=Brother_DCP_T300 ;;
esac
job=$(/usr/bin/mktemp)
trap 'rm -f "$job"' EXIT
printf '#CUPS-COMMAND\n%s\n' "$command" > "$job"

if [ "$command" = ReportLevels ]; then
    project_dir=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
    format=-t
    if [ "$1" = ink-xml ]; then
        format=-X
    fi
    if [ "$1" = ink-reference-status ]; then
        job_id=${2:-}
        if [ -z "$job_id" ]; then
            jobs=$(/usr/bin/lpstat -W all -o "$queue")
            job_id=$(printf '%s\n' "$jobs" | /usr/bin/awk -v prefix="$queue-" '
                index($1, prefix) == 1 {
                    id = substr($1, length(prefix) + 1)
                    if (id ~ /^[1-9][0-9]*$/ && id + 0 > latest + 0) latest = id
                }
                END { if (latest) print latest }
            ')
        fi
        case "$job_id" in
            ""|0|*[!0-9]*)
                echo "Could not identify the Brother reference job. Supply its numeric job ID." >&2
                exit 1
                ;;
        esac
        set -- -d existing_ink_job=1 -d "job-id=$job_id"
    else
        set --
    fi
    /usr/bin/ipptool "$format" -T 15 -f "$job" -d "job_title=$title" "$@" \
        "ipp://localhost:631/printers/$queue" "$project_dir/ink_levels.test"
else
    /usr/bin/lp -d "$queue" -n 1 -t "$title" \
        -o document-format=application/vnd.cups-command "$job"
fi
