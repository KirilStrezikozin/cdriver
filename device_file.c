#include "device_file.h"
#include "display.h"

#include <linux/blk-mq.h>
#include <linux/blkdev.h>
#include <linux/bvec.h>
#include <linux/errno.h>
#include <linux/highmem.h>
#include <linux/module.h>
#include <linux/printk.h>
#include <linux/slab.h>
#include <linux/string.h>

#define LCD_DISK_NAME "strezlcd"
#define LCD_NSECTORS (LCD_FB_BYTES / SECTOR_SIZE)
#define LCD_QUEUE_DEPTH 64 /* 32, 128 (power of 2) also work. */

static u8 *g_fb;

static int g_major;
static struct blk_mq_tag_set g_tag_set;
static struct gendisk *g_disk;

static const struct block_device_operations lcd_blk_fops = {
    .owner = THIS_MODULE,
};

static const struct blk_mq_ops lcd_mq_ops = {
    .queue_rq = lcd_queue_rq,
};

/* Copy one request's segments to/from the framebuffer. */
static blk_status_t lcd_handle_request(struct request *rq, bool *dirty) {
  loff_t pos = blk_rq_pos(rq) << SECTOR_SHIFT;
  bool write = (rq_data_dir(rq) == WRITE);
  struct req_iterator iter;
  struct bio_vec bvec;

  /* Do not process individual bio in request, process the whole request
   * segments. Block device for SPI LCD is probably not a good design choice
   * anyway, it would perfectly work with a character device driver, since we
   * only need to write out whole buffers. I would argue that using a block
   * device for this is unnecessary and overkill. Proof is the necessity for the
   * read branches here below. We never need to read pixel data back from LCD,
   * but because queues for block device are usually made for disks, SD cards,
   * SSDs, and this driver behaves like one, kernel performs a sector read
   * (device probing) like for a normal disk drive on load to know which device
   * was plugged. In this implementation, we follow the contract of "what was
   * written to `g_fb`, can be read back". Works fine. */
  rq_for_each_segment(bvec, rq, iter) {
    unsigned int len = bvec.bv_len;
    void *buf = bvec_kmap_local(&bvec);

    if (pos >= LCD_FB_BYTES) {
      /* Past the end of the panel: zero-fill reads, drop writes. */
      if (!write) {
        memset(buf, 0, len);
      }
    } else {
      unsigned int n = len;

      if (pos + n > LCD_FB_BYTES) {
        n = LCD_FB_BYTES - pos; /* Skip contents past buffer size. */
      }

      if (write) {
        memcpy(g_fb + pos, buf, n);
      } else {
        memcpy(buf, g_fb + pos, n);
      }

      /* Reads of a short tail return zeros for the remainder. */
      if (!write && n < len) {
        memset(buf + n, 0, len - n);
      }
    }

    kunmap_local(buf);
    pos += len;
  }

  if (write) {
    *dirty = true;
  }

  return BLK_STS_OK;
}

static blk_status_t lcd_queue_rq(struct blk_mq_hw_ctx *hctx,
                                 const struct blk_mq_queue_data *bd) {
  struct request *rq = bd->rq;
  bool dirty = false;
  blk_status_t status;

  blk_mq_start_request(rq);
  status = lcd_handle_request(rq, &dirty);
  blk_mq_end_request(rq, status);

  if (dirty && status == BLK_STS_OK) {
    lcd_display_refresh(g_fb, LCD_FB_BYTES);
  }

  return status;
}

int register_device(void) {
  int result;

  pr_notice("strezikozin-driver: register_device() called.\n");

  g_fb = kzalloc(LCD_FB_BYTES, GFP_KERNEL);
  if (!g_fb) {
    pr_err("strezikozin-driver: failed to allocate framebuffer\n");
    return -ENOMEM;
  }

  result = lcd_display_init();
  if (result) {
    pr_err("strezikozin-driver: display init failed: %d\n", result);
    goto err_free_fb;
  }

  /* Start from a cleared (black) screen. */
  lcd_display_refresh(g_fb, LCD_FB_BYTES);

  result = register_blkdev(0, LCD_DISK_NAME);
  if (result < 0) {
    pr_err("strezikozin-driver: register_blkdev failed: %d\n", result);
    goto err_display;
  }
  g_major = result;

  memset(&g_tag_set, 0, sizeof(g_tag_set));
  g_tag_set.ops = &lcd_mq_ops;
  g_tag_set.nr_hw_queues = 1; /* 1 queue. */
  g_tag_set.queue_depth = LCD_QUEUE_DEPTH;
  g_tag_set.numa_node = NUMA_NO_NODE;
  g_tag_set.cmd_size = 0;

  /*
   * LCD lib switches GPIO pins states, which is blocking. Also `GFP_KERNEL`
   * to alloc buffer is blocking. `BLK_MQ_F_BLOCKING` saves from kernel panic
   * due to non-atomic scheduling issues. If it was not an LCD but an NVME SSD,
   * the default non-blocking flag is correct.
   */
  g_tag_set.flags = BLK_MQ_F_BLOCKING;
  result = blk_mq_alloc_tag_set(&g_tag_set);
  if (result) {
    pr_err("strezikozin-driver: blk_mq_alloc_tag_set failed: %d\n", result);
    goto err_unregister_blkdev;
  }

  g_disk = blk_mq_alloc_disk(&g_tag_set, NULL, NULL);
  if (IS_ERR(g_disk)) {
    result = PTR_ERR(g_disk);
    pr_err("strezikozin-driver: blk_mq_alloc_disk failed: %d\n", result);
    goto err_free_tag_set;
  }

  g_disk->major = g_major;
  g_disk->first_minor = 0;
  g_disk->minors = 1;
  g_disk->fops = &lcd_blk_fops;
  g_disk->private_data = NULL;
  g_disk->flags |= GENHD_FL_NO_PART; /* Do not part data. */
  snprintf(g_disk->disk_name, DISK_NAME_LEN, "%s", LCD_DISK_NAME);
  set_capacity(g_disk, LCD_NSECTORS); /* Number of sectors to fit LCD buff. */

  result = add_disk(g_disk);
  if (result) {
    pr_err("strezikozin-driver: add_disk failed: %d\n", result);
    goto err_put_disk;
  }

  pr_notice(
      "strezikozin-driver: /dev/%s ready, %u sectors (%u bytes), major %d\n",
      LCD_DISK_NAME, (unsigned int)LCD_NSECTORS, (unsigned int)LCD_FB_BYTES,
      g_major);
  return 0;

err_put_disk:
  put_disk(g_disk);
  g_disk = NULL;
err_free_tag_set:
  blk_mq_free_tag_set(&g_tag_set);
err_unregister_blkdev:
  unregister_blkdev(g_major, LCD_DISK_NAME);
  g_major = 0;
err_display:
  lcd_display_exit();
err_free_fb:
  kfree(g_fb);
  g_fb = NULL;
  return result;
}

void unregister_device(void) {
  pr_notice("strezikozin-driver: unregister_device() is called\n");

  if (g_disk) {
    del_gendisk(g_disk);
    put_disk(g_disk);
    g_disk = NULL;
  }

  blk_mq_free_tag_set(&g_tag_set);

  if (g_major) {
    unregister_blkdev(g_major, LCD_DISK_NAME);
    g_major = 0;
  }

  lcd_display_exit();

  kfree(g_fb);
  g_fb = NULL;

  pr_info("strezikozin-driver: Unregistered\n");
}
