#include "display.h"

#include <linux/delay.h>
#include <linux/device.h>
#include <linux/gpio/consumer.h>
#include <linux/gpio/machine.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/printk.h>
#include <linux/spi/spi.h>

static int spi_bus = 0;
module_param(spi_bus, int, 0444);
MODULE_PARM_DESC(spi_bus, "SPI bus number (default 0 -> /dev/spidev0.x)");

static int spi_cs = 0;
module_param(spi_cs, int, 0444);
MODULE_PARM_DESC(spi_cs, "SPI chip-select / CE line (default 0 -> CE0/GPIO8)");

static int spi_speed_hz = 24000000;
module_param(spi_speed_hz, int, 0444);
MODULE_PARM_DESC(spi_speed_hz, "SPI clock in Hz (default 24 MHz)");

static char *gpiochip = "pinctrl-rp1";
module_param(gpiochip, charp, 0444);
MODULE_PARM_DESC(
    gpiochip, "Label of the gpiochip carrying DC/RST/BL (default pinctrl-rp1)");

static int gpio_dc = 25;
module_param(gpio_dc, int, 0444);
MODULE_PARM_DESC(gpio_dc, "BCM GPIO for Data/Command (default 25)");

static int gpio_rst = 27;
module_param(gpio_rst, int, 0444);
MODULE_PARM_DESC(gpio_rst, "BCM GPIO for Reset (default 27)");

static int gpio_bl = 24;
module_param(gpio_bl, int, 0444);
MODULE_PARM_DESC(gpio_bl, "BCM GPIO for Backlight, -1 to disable (default 24)");

static struct spi_device *lcd_spi;
static struct gpio_desc *gpio_dc_desc;
static struct gpio_desc *gpio_rst_desc;
static struct gpio_desc *gpio_bl_desc;

static struct gpiod_lookup_table lcd_gpio_lookup = {
    .dev_id = NULL,
    .table =
        {
            GPIO_LOOKUP("pinctrl-rp1", 25, "dc", GPIO_ACTIVE_HIGH),
            GPIO_LOOKUP("pinctrl-rp1", 27, "reset", GPIO_ACTIVE_HIGH),
            GPIO_LOOKUP("pinctrl-rp1", 24, "backlight", GPIO_ACTIVE_HIGH),
            {},
        },
};
static bool lcd_gpio_lookup_added;

static int lcd_send_cmd(u8 cmd) {
  gpiod_set_value_cansleep(gpio_dc_desc, 0); /* DC low = command */
  return spi_write(lcd_spi, &cmd, 1);
}

static int lcd_send_data(const u8 *data, size_t len) {
  gpiod_set_value_cansleep(gpio_dc_desc, 1); /* DC high = data */
  return spi_write(lcd_spi, data, len);
}

static int lcd_send_data8(u8 v) { return lcd_send_data(&v, 1); }

static void lcd_reset(void) {
  gpiod_set_value_cansleep(gpio_rst_desc, 1);
  msleep(100);
  gpiod_set_value_cansleep(gpio_rst_desc, 0);
  msleep(100);
  gpiod_set_value_cansleep(gpio_rst_desc, 1);
  msleep(100);
}

static void lcd_init_reg(void) {
  lcd_send_cmd(0x3A);
  lcd_send_data8(0x05); /* 16-bit/pixel (RGB565) */

  /* ST7735R frame rate */
  lcd_send_cmd(0xB1);
  lcd_send_data8(0x01);
  lcd_send_data8(0x2C);
  lcd_send_data8(0x2D);
  lcd_send_cmd(0xB2);
  lcd_send_data8(0x01);
  lcd_send_data8(0x2C);
  lcd_send_data8(0x2D);
  lcd_send_cmd(0xB3);
  lcd_send_data8(0x01);
  lcd_send_data8(0x2C);
  lcd_send_data8(0x2D);
  lcd_send_data8(0x01);
  lcd_send_data8(0x2C);
  lcd_send_data8(0x2D);

  lcd_send_cmd(0xB4); /* column inversion */
  lcd_send_data8(0x07);

  /* ST7735R power sequence */
  lcd_send_cmd(0xC0);
  lcd_send_data8(0xA2);
  lcd_send_data8(0x02);
  lcd_send_data8(0x84);
  lcd_send_cmd(0xC1);
  lcd_send_data8(0xC5);
  lcd_send_cmd(0xC2);
  lcd_send_data8(0x0A);
  lcd_send_data8(0x00);
  lcd_send_cmd(0xC3);
  lcd_send_data8(0x8A);
  lcd_send_data8(0x2A);
  lcd_send_cmd(0xC4);
  lcd_send_data8(0x8A);
  lcd_send_data8(0xEE);

  lcd_send_cmd(0xC5); /* VCOM */
  lcd_send_data8(0x0E);

  /* ST7735R gamma sequence */
  lcd_send_cmd(0xE0);
  lcd_send_data8(0x0F);
  lcd_send_data8(0x1A);
  lcd_send_data8(0x0F);
  lcd_send_data8(0x18);
  lcd_send_data8(0x2F);
  lcd_send_data8(0x28);
  lcd_send_data8(0x20);
  lcd_send_data8(0x22);
  lcd_send_data8(0x1F);
  lcd_send_data8(0x1B);
  lcd_send_data8(0x23);
  lcd_send_data8(0x37);
  lcd_send_data8(0x00);
  lcd_send_data8(0x07);
  lcd_send_data8(0x02);
  lcd_send_data8(0x10);
  lcd_send_cmd(0xE1);
  lcd_send_data8(0x0F);
  lcd_send_data8(0x1B);
  lcd_send_data8(0x0F);
  lcd_send_data8(0x17);
  lcd_send_data8(0x33);
  lcd_send_data8(0x2C);
  lcd_send_data8(0x29);
  lcd_send_data8(0x2E);
  lcd_send_data8(0x30);
  lcd_send_data8(0x30);
  lcd_send_data8(0x39);
  lcd_send_data8(0x3F);
  lcd_send_data8(0x00);
  lcd_send_data8(0x07);
  lcd_send_data8(0x03);
  lcd_send_data8(0x10);

  lcd_send_cmd(0xF0); /* enable test command */
  lcd_send_data8(0x01);
  lcd_send_cmd(0xF6); /* disable ram power save mode */
  lcd_send_data8(0x00);

  lcd_send_cmd(0x36); /* MADCTL: HORIZONTAL scan direction */
  lcd_send_data8(0x70);

  lcd_send_cmd(0x11); /* sleep out */
  msleep(120);
  lcd_send_cmd(0x29); /* display on */
  msleep(120);
}

/* Address the full screen and leave the controller ready for a RAM write. */
static void lcd_set_full_window(void) {
  /* Column address set; the panel uses a +1 start offset. */
  lcd_send_cmd(0x2A);
  lcd_send_data8(0x00);
  lcd_send_data8(0x01);
  lcd_send_data8(0x00);
  lcd_send_data8(LCD_WIDTH);
  /* Row address set. */
  lcd_send_cmd(0x2B);
  lcd_send_data8(0x00);
  lcd_send_data8(0x01);
  lcd_send_data8(0x00);
  lcd_send_data8(LCD_HEIGHT);
  /* Memory write. */
  lcd_send_cmd(0x2C);
}

int lcd_display_refresh(const u8 *fb, size_t len) {
  int ret;

  if (len < LCD_FB_BYTES)
    return -EINVAL;

  lcd_set_full_window();

  /*
   * Stream the whole frame in a single transfer so CS stays asserted for
   * the duration of the RAM write. fb is kmalloc'd by the block layer, so
   * it is contiguous.
   */
  ret = lcd_send_data(fb, LCD_FB_BYTES);
  if (ret)
    dev_err(&lcd_spi->dev, "frame transfer failed: %d\n", ret);
  return ret;
}

/*
 * Find the SPI controller for @bus by looking at whichever child spi_device the
 * Pi already created (spidev), and free the chip-select we want to claim by
 * unregistering whatever currently occupies it. Returns the controller (its
 * refcount is not held: it stays alive as long as one of its devices does, and
 * our new device will keep it pinned).
 */
static struct spi_controller *lcd_acquire_controller(int bus, int cs) {
  struct spi_controller *ctlr = NULL;
  struct device *dev;
  char name[24];
  int probe;

  /* Any existing child on this bus gives us a handle on the controller. */
  for (probe = 0; probe < 2 && !ctlr; probe++) {
    snprintf(name, sizeof(name), "spi%d.%d", bus, probe);
    dev = bus_find_device_by_name(&spi_bus_type, NULL, name);
    if (dev) {
      ctlr = to_spi_device(dev)->controller;
      put_device(dev);
    }
  }
  if (!ctlr) {
    pr_err("strezikozin-lcd: no SPI device on bus %d; is SPI enabled?\n", bus);
    return NULL;
  }

  /* Free the target chip-select if something (spidev) holds it. */
  snprintf(name, sizeof(name), "spi%d.%d", bus, cs);
  dev = bus_find_device_by_name(&spi_bus_type, NULL, name);
  if (dev) {
    pr_info("strezikozin-lcd: releasing %s to claim the chip-select\n", name);
    spi_unregister_device(to_spi_device(dev));
    put_device(dev);
  }

  return ctlr;
}

int lcd_display_init(void) {
  struct spi_controller *ctlr;
  struct spi_board_info info = {
      .modalias = "strezikozin-lcd",
      .mode = SPI_MODE_0,
  };
  int ret;

  ctlr = lcd_acquire_controller(spi_bus, spi_cs);
  if (!ctlr)
    return -ENODEV;

  info.bus_num = spi_bus;
  info.chip_select = spi_cs;
  info.max_speed_hz = spi_speed_hz;

  lcd_spi = spi_new_device(ctlr, &info);
  if (!lcd_spi) {
    pr_err("strezikozin-lcd: spi_new_device failed\n");
    return -ENODEV;
  }
  lcd_spi->bits_per_word = 8;
  ret = spi_setup(lcd_spi);
  if (ret) {
    dev_err(&lcd_spi->dev, "spi_setup failed: %d\n", ret);
    goto err_unregister;
  }

  /* Patch the gpiod lookup table from the module params and register it. */
  lcd_gpio_lookup.dev_id = dev_name(&lcd_spi->dev);
  lcd_gpio_lookup.table[0].key = gpiochip;
  lcd_gpio_lookup.table[0].chip_hwnum = gpio_dc;
  lcd_gpio_lookup.table[1].key = gpiochip;
  lcd_gpio_lookup.table[1].chip_hwnum = gpio_rst;
  lcd_gpio_lookup.table[2].key = gpiochip;
  lcd_gpio_lookup.table[2].chip_hwnum = gpio_bl;
  gpiod_add_lookup_table(&lcd_gpio_lookup);
  lcd_gpio_lookup_added = true;

  gpio_dc_desc = gpiod_get(&lcd_spi->dev, "dc", GPIOD_OUT_LOW);
  if (IS_ERR(gpio_dc_desc)) {
    ret = PTR_ERR(gpio_dc_desc);
    dev_err(&lcd_spi->dev, "failed to get DC gpio: %d\n", ret);
    goto err_lookup;
  }
  gpio_rst_desc = gpiod_get(&lcd_spi->dev, "reset", GPIOD_OUT_HIGH);
  if (IS_ERR(gpio_rst_desc)) {
    ret = PTR_ERR(gpio_rst_desc);
    dev_err(&lcd_spi->dev, "failed to get RST gpio: %d\n", ret);
    goto err_put_dc;
  }
  /* Backlight is optional (pass gpio_bl=-1 if it is hard-wired to VCC). */
  if (gpio_bl >= 0) {
    gpio_bl_desc = gpiod_get(&lcd_spi->dev, "backlight", GPIOD_OUT_HIGH);
    if (IS_ERR(gpio_bl_desc)) {
      ret = PTR_ERR(gpio_bl_desc);
      dev_err(&lcd_spi->dev, "failed to get BL gpio: %d\n", ret);
      goto err_put_rst;
    }
  }

  lcd_reset();
  lcd_init_reg();
  if (gpio_bl_desc)
    gpiod_set_value_cansleep(gpio_bl_desc, 1); /* backlight on */

  dev_info(&lcd_spi->dev, "ST7735R %dx%d ready on %s @ %d Hz\n", LCD_WIDTH,
           LCD_HEIGHT, dev_name(&lcd_spi->dev), spi_speed_hz);
  return 0;

err_put_rst:
  gpiod_put(gpio_rst_desc);
  gpio_rst_desc = NULL;
err_put_dc:
  gpiod_put(gpio_dc_desc);
  gpio_dc_desc = NULL;
err_lookup:
  gpiod_remove_lookup_table(&lcd_gpio_lookup);
  lcd_gpio_lookup_added = false;
err_unregister:
  spi_unregister_device(lcd_spi);
  lcd_spi = NULL;
  return ret;
}

void lcd_display_exit(void) {
  if (gpio_bl_desc) {
    gpiod_set_value_cansleep(gpio_bl_desc, 0); /* backlight off */
    gpiod_put(gpio_bl_desc);
    gpio_bl_desc = NULL;
  }
  if (gpio_rst_desc) {
    gpiod_put(gpio_rst_desc);
    gpio_rst_desc = NULL;
  }
  if (gpio_dc_desc) {
    gpiod_put(gpio_dc_desc);
    gpio_dc_desc = NULL;
  }
  if (lcd_gpio_lookup_added) {
    gpiod_remove_lookup_table(&lcd_gpio_lookup);
    lcd_gpio_lookup_added = false;
  }
  if (lcd_spi) {
    spi_unregister_device(lcd_spi);
    lcd_spi = NULL;
  }
}
