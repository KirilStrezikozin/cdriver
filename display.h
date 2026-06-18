#ifndef DISPLAY_H_
#define DISPLAY_H_

#include <linux/types.h>

/*
 * Geometry of the Waveshare 1.8" ST7735R panel (the same one WSPico drives),
 * used here in HORIZONTAL orientation: 160 wide x 128 high, 16bpp RGB565.
 * The framebuffer is therefore a flat, row-major RGB565 (big-endian on the
 * wire) buffer of exactly LCD_FB_BYTES bytes.
 */
#define LCD_WIDTH 160
#define LCD_HEIGHT 128
#define LCD_BPP 2
#define LCD_FB_BYTES (LCD_WIDTH * LCD_HEIGHT * LCD_BPP)

/*
 * Acquire the SPI controller, instantiate the panel as an spi_device, grab the
 * DC/RST/BL GPIOs and run the ST7735R power-on sequence. Must be called from a
 * sleepable context. Returns 0 on success or a negative errno.
 */
int lcd_display_init(void);

/* Tear everything down: release GPIOs and unregister the spi_device. */
void lcd_display_exit(void);

/*
 * Push a full frame to the panel. @fb must point to at least LCD_FB_BYTES of
 * RGB565 (big-endian) pixel data. Sleeps (does SPI), so never call from atomic
 * context. Returns 0 on success or a negative errno.
 */
int lcd_display_refresh(const u8 *fb, size_t len);

#endif /* DISPLAY_H_ */
