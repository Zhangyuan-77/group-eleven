#!/bin/bash
# demo.sh - one-click demo script for the ramdisk block device driver
# Usage: chmod +x demo.sh && ./demo.sh

set -e
DEV=/dev/ramdisk
MNT=/mnt/ramdisk

echo "===== 1. Build the kernel module ====="
make

echo "===== 2. Remove the old module (if loaded) ====="
sudo rmmod ramdisk 2>/dev/null || true

echo "===== 3. Load the driver ====="
sudo insmod ramdisk.ko
dmesg | tail -5

echo "===== 4. Check the block device node ====="
ls -l $DEV
lsblk | grep ramdisk || true

echo "===== 5. Format as ext4 ====="
sudo mkfs.ext4 $DEV

echo "===== 6. Mount and test read/write ====="
sudo mkdir -p $MNT
sudo mount $DEV $MNT
echo "Hello block device driver" | sudo tee $MNT/hello.txt
echo "--- Read back the file ---"
cat $MNT/hello.txt
echo "--- Mount status ---"
df -h $MNT

echo "===== 7. Unmount ====="
sudo umount $MNT
sudo rmmod ramdisk
echo "Demo done. Data is gone after unmount, which proves it is a RAM disk."
