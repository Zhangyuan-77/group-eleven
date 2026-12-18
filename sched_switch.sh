#!/bin/bash
# sched_switch.sh - detect disks and switch the I/O scheduler
# Usage:
#   ./sched_switch.sh list               list disks and available schedulers
#   ./sched_switch.sh set mq-deadline    switch scheduler (needs sudo)

DEV=${DEV:-sda}
SCHED_FILE="/sys/block/${DEV}/queue/scheduler"

list_sched() {
    echo "===== Block devices ====="
    lsblk -d -o NAME,TYPE,ROTA,SIZE,MODEL
    echo
    echo "===== Available schedulers for /dev/$DEV ====="
    if [ -r "$SCHED_FILE" ]; then
        cat "$SCHED_FILE"
        echo
        echo "Current scheduler: $(sed -n 's/.*\[\(.*\)\].*/\1/p' "$SCHED_FILE")"
    else
        echo "Cannot find $SCHED_FILE"
        echo "Hint: set the DEV variable to your disk name, e.g. DEV=nvme0n1 ./sched_switch.sh list"
    fi
}

set_sched() {
    local wanted=$1
    if [ -z "$wanted" ]; then
        echo "Usage: sudo ./sched_switch.sh set <scheduler-name>"; exit 1;
    fi
    if grep -q "\[$wanted\]" "$SCHED_FILE" 2>/dev/null; then
        echo "Scheduler is already $wanted"; return 0
    fi
    if grep -qw "$wanted" "$SCHED_FILE" 2>/dev/null; then
        echo "$wanted" | sudo tee "$SCHED_FILE" >/dev/null
        echo "Switched to: $(sed -n 's/.*\[\(.*\)\].*/\1/p' "$SCHED_FILE")"
    else
        echo "Scheduler $wanted is not available. Choices: $(cat "$SCHED_FILE")"
        exit 1
    fi
}

case "$1" in
    list) list_sched ;;
    set)  set_sched "$2" ;;
    *)    echo "Usage: $0 list | $0 set <scheduler-name>"; exit 1 ;;
esac
