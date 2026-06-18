#include "device_file.h"
#include <linux/init.h>   /* module_init, module_exit */
#include <linux/module.h> /* version info, MODULE_LICENSE, MODULE_AUTHOR */

MODULE_DESCRIPTION("Simple Linux driver");
MODULE_LICENSE("GPL");
MODULE_AUTHOR("Apriorit, Inc");

static int strezikozin_driver_init(void) {
  int result = 0;
  pr_notice("strezikozin-driver: Initialization started\n");

  result = register_device();
  if (result) {
    pr_notice("strezikozin-driver: Failed to register character device\n");
  }
  return result;
}

static void strezikozin_driver_exit(void) {
  pr_notice("strezikozin-driver: Exiting\n");
  unregister_device();
}

module_init(strezikozin_driver_init);
module_exit(strezikozin_driver_exit);
