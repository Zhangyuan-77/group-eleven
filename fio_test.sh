#!/bin/bash
# fio_test.sh - sequential/random read-write benchmark for different I/O schedulers
# Switch the scheduler with sched_switch.sh first, then run this script.
# Results are saved separately under the scheduler name.
#
# Usage:
#   SCHED=mq-deadline DEV=sda ./fio_test.sh
#
# Note: to avoid damaging system disk data, this tests a separate test file
#       (not a raw device) by default. To test a raw device, set DEVICE_MODE=1
#       and point to an empty secondary disk (dangerous - double check).

DEV=${DEV:-sda}
SCHED=${SCHED:-$(sed -n 's/.*\[\(.*\)\].*/\1/p' /sys/block/$DEV/queue/scheduler 2>/dev/null)}
TESTFILE=${TESTFILE:-./fio_testfile}
SIZE=${SIZE:-256M}
RUNTIME=${RUNTIME:-20}

echo "===== fio test: scheduler=$SCHED device=/dev/$DEV ====="

# Prepare the test file in the test directory; never touch system partitions
if [ ! -f "$TESTFILE" ]; then
    echo "Creating test file $TESTFILE ($SIZE)"
    fallocate -l "$SIZE" "$TESTFILE" 2>/dev/null || dd if=/dev/zero of="$TESTFILE" bs=1M count=256 status=none
fi

mkdir -p results

run_case() {
    local name=$1 rw=$2
    echo "--- Running $name ($rw) ---"
    fio --name="${SCHED}_${name}" \
        --filename="$TESTFILE" \
        --rw="$rw" \
        --bs=4k \
        --size="$SIZE" \
        --numjobs=4 \
        --runtime="$RUNTIME" \
        --time_based \
        --direct=1 \
        --group_reporting \
        --output="results/${SCHED}_${name}.log"
}

run_case seqread  read
run_case seqwrite write
run_case randread randread
run_case randwrite randwrite

echo "Results saved in results/ with prefix $SCHED"
