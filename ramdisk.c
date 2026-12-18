/*
 * ramdisk.c - A memory-backed block device driver (OS course extension lab)
 *
 * This is a real kernel block device driver: it uses a 16MB memory region
 * to emulate a disk and handles read/write requests with the blk-mq framework.
 * After insmod, the kernel automatically creates the /dev/ramdisk node,
 * which can be formatted, mounted, and read/written with dd. Data is gone
 * after umount/rmmod.
 *
 * Difference from the mandatory lab: Lab 3 is a "character device driver",
 * while this is a "block device driver". They are different device classes
 * and different kernel frameworks (cdev vs gendisk + blk-mq), so there is no
 * overlap, and it directly matches Chapter 7 "Device Management / Block
 * Devices / Disks".
 *
 * Requirements: Linux 5.14+ kernel (Ubuntu 22.04 / 24.04 both work)
 *   sudo apt install build-essential linux-headers-$(uname -r)
 *   make && sudo insmod ramdisk.ko
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/blkdev.h>
#include <linux/blk-mq.h>
#include <linux/bio.h>
#include <linux/vmalloc.h>
#include <linux/highmem.h>
#include <linux/string.h>

#define RAMDISK_NAME "ramdisk"
#define RAMDISK_SIZE (16 * 1024 * 1024)   /* 16 MB */
#define RAMDISK_SECTOR_SHIFT 9            /* 512 bytes per sector */

static int ramdisk_major;                 /* dynamically assigned major number */
static u8 *ramdisk_data;                  /* memory buffer emulating the disk */
static struct blk_mq_tag_set ramdisk_tag_set;
static struct gendisk *ramdisk_disk;

/* ---------- Core: handle one I/O request (read/write the memory buffer) ---------- */
static blk_status_t ramdisk_queue_rq(struct blk_mq_hw_ctx *hctx,
                                     const struct blk_mq_queue_data *bd)
{
    struct request *rq = bd->rq;
    struct bio *bio;
    blk_status_t ret = BLK_STS_OK;

    blk_mq_start_request(rq);

    /* One request may contain multiple bios; process them one by one */
    __rq_for_each_bio(bio, rq) {
        struct bio_vec bvec;
        struct bvec_iter iter;
        sector_t sector = bio->bi_iter.bi_sector;   /* starting sector */

        bio_for_each_segment(bvec, bio, iter) {
            unsigned int len = bvec.bv_len;
            char *buf = page_address(bvec.bv_page) + bvec.bv_offset;
            sector_t offset = sector << RAMDISK_SECTOR_SHIFT;

            /* Bounds check: an improvement often missing from AI drafts */
            if (offset + len > RAMDISK_SIZE) {
                pr_err("ramdisk: I/O out of bounds sector=%llu len=%u\n",
                       (unsigned long long)sector, len);
                ret = BLK_STS_IOERR;
                break;
            }

            if (bio_data_dir(bio) == WRITE)
                memcpy(ramdisk_data + offset, buf, len);
            else
                memcpy(buf, ramdisk_data + offset, len);

            sector += len >> RAMDISK_SECTOR_SHIFT;  /* advance to the next sector */
        }
        if (ret != BLK_STS_OK)
            break;
    }

    blk_mq_end_request(rq, ret);
    return ret;
}

static const struct blk_mq_ops ramdisk_mq_ops = {
    .queue_rq = ramdisk_queue_rq,
};

/* Block device operations: no special operations needed, only the owner */
static const struct block_device_operations ramdisk_fops = {
    .owner = THIS_MODULE,
};

/* ---------- Module initialization ---------- */
static int __init ramdisk_init(void)
{
    int ret;

    /* 1. Allocate a major number (0 = dynamic) */
    ret = register_blkdev(0, RAMDISK_NAME);
    if (ret < 0) {
        pr_err("ramdisk: register_blkdev failed %d\n", ret);
        return ret;
    }
    ramdisk_major = ret;

    /* 2. Allocate the memory that emulates the disk */
    ramdisk_data = vmalloc(RAMDISK_SIZE);
    if (!ramdisk_data) {
        pr_err("ramdisk: memory allocation failed\n");
        ret = -ENOMEM;
        goto out_unregister;
    }
    memset(ramdisk_data, 0, RAMDISK_SIZE);

    /* 3. Configure the blk-mq tag set */
    memset(&ramdisk_tag_set, 0, sizeof(ramdisk_tag_set));
    ramdisk_tag_set.ops = &ramdisk_mq_ops;
    ramdisk_tag_set.nr_hw_queues = 1;
    ramdisk_tag_set.queue_depth = 128;
    ramdisk_tag_set.cmd_size = 0;
    ramdisk_tag_set.flags = BLK_MQ_F_SHOULD_MERGE;
    ramdisk_tag_set.driver_data = NULL;

    ret = blk_mq_alloc_tag_set(&ramdisk_tag_set);
    if (ret) {
        pr_err("ramdisk: blk_mq_alloc_tag_set failed %d\n", ret);
        goto out_free_mem;
    }

    /* 4. Allocate the gendisk and request queue */
    ramdisk_disk = blk_mq_alloc_disk(&ramdisk_tag_set, NULL);
    if (IS_ERR(ramdisk_disk)) {
        ret = PTR_ERR(ramdisk_disk);
        pr_err("ramdisk: blk_mq_alloc_disk failed %d\n", ret);
        goto out_free_tags;
    }

    /* 5. Set the disk parameters */
    blk_queue_logical_block_size(ramdisk_disk->queue, 1 << RAMDISK_SECTOR_SHIFT);
    set_capacity(ramdisk_disk, RAMDISK_SIZE >> RAMDISK_SECTOR_SHIFT);

    ramdisk_disk->major = ramdisk_major;
    ramdisk_disk->first_minor = 0;
    ramdisk_disk->minors = 1;
    ramdisk_disk->fops = &ramdisk_fops;
    strcpy(ramdisk_disk->disk_name, RAMDISK_NAME);

    /* 6. Register the disk: devtmpfs automatically creates /dev/ramdisk */
    add_disk(ramdisk_disk);

    pr_info("ramdisk: loaded /dev/%s, capacity %d MB, major %d\n",
            RAMDISK_NAME, RAMDISK_SIZE >> 20, ramdisk_major);
    return 0;

out_free_tags:
    blk_mq_free_tag_set(&ramdisk_tag_set);
out_free_mem:
    vfree(ramdisk_data);
out_unregister:
    unregister_blkdev(ramdisk_major, RAMDISK_NAME);
    return ret;
}

/* ---------- Module cleanup ---------- */
static void __exit ramdisk_exit(void)
{
    del_gendisk(ramdisk_disk);
    put_disk(ramdisk_disk);
    blk_mq_free_tag_set(&ramdisk_tag_set);
    unregister_blkdev(ramdisk_major, RAMDISK_NAME);
    vfree(ramdisk_data);
    pr_info("ramdisk: unloaded\n");
}

module_init(ramdisk_init);
module_exit(ramdisk_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("OS Lab");
MODULE_DESCRIPTION("A simple blk-mq ramdisk driver for OS device management lab");
