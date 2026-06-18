#include "device_file.h"
#include <linux/init.h>   /* module_init, module_exit */
#include <linux/module.h> /* version info, MODULE_LICENSE, MODULE_AUTHOR */

MODULE_DESCRIPTION(
    "Block device driver streaming uploaded images to an ST7735R SPI LCD");
MODULE_LICENSE("GPL");
MODULE_AUTHOR("Kiril Strezikozin");

static int strezikozin_driver_init(void) {
  int result = 0;
  pr_notice("strezikozin-driver: Initialization started\n");

  result = register_device();
  if (result) {
    pr_notice("strezikozin-driver: Failed to register block device\n");
  }
  return result;
}

static void strezikozin_driver_exit(void) {
  pr_notice("strezikozin-driver: Exiting\n");
  unregister_device();
}

module_init(strezikozin_driver_init);
module_exit(strezikozin_driver_exit);
