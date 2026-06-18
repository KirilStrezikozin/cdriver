#include "device_file.h"
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/errno.h>   /* error codes */
#include <linux/fs.h>      /* file stuff */
#include <linux/module.h>  /* THIS_MODULE */
#include <linux/printk.h>  /* pr_* */
#include <linux/slab.h>    /* kmalloc(), kfree() */
#include <linux/uaccess.h> /* copy_to_user(), copy_from_user() */

#define DEVICE_BUFFER_SIZE 1024

static const char g_s_Hello_World_string[] = "Hello world from kernel mode!\n";

static char *g_buffer = NULL;
/* Number of valid bytes currently queued at the front of g_buffer. */
static size_t g_buffer_data_size = 0;

static ssize_t device_file_read(struct file *file_ptr, char __user *user_buffer,
                                size_t count, loff_t *position) {
  pr_notice(
      "strezikozin-driver: Read from device file, queued = %u, read bytes "
      "count = %u\n",
      (unsigned int)g_buffer_data_size, (unsigned int)count);

  if (g_buffer_data_size == 0)
    return 0;

  if (count > g_buffer_data_size)
    count = g_buffer_data_size;

  if (copy_to_user(user_buffer, g_buffer, count) != 0)
    return -EFAULT;

  g_buffer_data_size -= count;
  memmove(g_buffer, g_buffer + count, g_buffer_data_size);

  return count;
}

static ssize_t device_file_write(struct file *file_ptr,
                                 const char __user *user_buffer, size_t count,
                                 loff_t *position) {
  /* Append to the end of the queued data. */
  size_t offset = g_buffer_data_size;

  pr_notice("strezikozin-driver: Write (append) to device file, queued = %u, "
            "write bytes count = %u\n",
            (unsigned int)offset, (unsigned int)count);

  if (offset >= DEVICE_BUFFER_SIZE)
    return -ENOSPC;

  if (offset + count > DEVICE_BUFFER_SIZE)
    count = DEVICE_BUFFER_SIZE - offset;

  if (copy_from_user(g_buffer + offset, user_buffer, count) != 0)
    return -EFAULT;

  g_buffer_data_size = offset + count;

  return count;
}

static const struct file_operations strezikozin_driver_fops = {
    .owner = THIS_MODULE,
    .read = device_file_read,
    .write = device_file_write,
};

static const char device_name[] = "strezikozin-driver";
static const char class_name[] = "strezikozin-driver-class";
dev_t g_devno = 0;
struct cdev g_cdev = {};
static struct class *g_class = NULL;
static struct device *g_device = NULL;

int register_device(void) {
  int result = 0;

  pr_notice("strezikozin-driver: register_device() is called.\n");

  g_buffer = kmalloc(DEVICE_BUFFER_SIZE, GFP_KERNEL);
  if (!g_buffer) {
    pr_err("strezikozin-driver: failed to allocate device buffer\n");
    result = -ENOMEM;
    goto err_out;
  }

  /* Copy initial message into buffer so it can be read right away. */
  g_buffer_data_size = sizeof(g_s_Hello_World_string);
  memcpy(g_buffer, g_s_Hello_World_string, g_buffer_data_size);

  unsigned baseminor = 0;
  unsigned minor_count_required = 1;
  result = alloc_chrdev_region(&g_devno, baseminor, minor_count_required,
                               device_name);
  if (result) {
    pr_err("strezikozin-driver: alloc_chrdev_region failed: %d\n", result);
    goto err_out;
  }

  cdev_init(&g_cdev, &strezikozin_driver_fops);
  g_cdev.owner = THIS_MODULE;
  result = cdev_add(&g_cdev, g_devno, minor_count_required);
  if (result) {
    pr_err("strezikozin-driver: cdev_add failed: %d\n", result);
    goto err_unregister_chrdev_region;
  }

  g_class = class_create(class_name);
  if (IS_ERR(g_class)) {
    result = PTR_ERR(g_class);
    pr_err("strezikozin-driver: class_create failed: %d\n", result);
    goto err_cdev_del;
  }

  g_device = device_create(g_class, NULL, g_devno, NULL, device_name);
  if (IS_ERR(g_device)) {
    result = PTR_ERR(g_device);
    pr_err("strezikozin-driver: device_create failed: %d\n", result);
    goto err_class_destroy;
  }

  pr_notice(
      "strezikozin-driver: Registered character device with major number = "
      "%i, minor number = %i\n",
      MAJOR(g_devno), MINOR(g_devno));
  return 0;

err_class_destroy:
  if (!IS_ERR_OR_NULL(g_class)) {
    class_destroy(g_class);
    g_class = NULL;
  }

err_cdev_del:
  cdev_del(&g_cdev);

err_unregister_chrdev_region:
  if (g_devno) {
    unsigned minor_count_allocated = 1;
    unregister_chrdev_region(g_devno, minor_count_allocated);
    g_devno = 0;
  }

err_out:
  kfree(g_buffer);
  g_buffer = NULL;
  g_buffer_data_size = 0;
  return result;
}

void unregister_device(void) {
  pr_notice("strezikozin-driver: unregister_device() is called\n");

  if (!IS_ERR_OR_NULL(g_device)) {
    device_destroy(g_class, g_devno);
    g_device = NULL;
  }

  if (!IS_ERR_OR_NULL(g_class)) {
    class_destroy(g_class);
    g_class = NULL;
  }

  cdev_del(&g_cdev);

  if (g_devno) {
    unsigned minor_count_allocated = 1;
    unregister_chrdev_region(g_devno, minor_count_allocated);
    g_devno = 0;
  }

  kfree(g_buffer);
  g_buffer = NULL;
  g_buffer_data_size = 0;

  pr_info("strezikozin-driver: Unregistered\n");
}
