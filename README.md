# strezlcd — image-upload block device for an ST7735R SPI LCD

A Linux **block device driver** that turns a Waveshare 1.8" ST7735R LCD
(160×128, RGB565) into a tiny disk. Whatever you write to the device is the
framebuffer, and every write is flushed to the panel over SPI — so "uploading an
image" is just writing 40 KiB of pixel data to `/dev/strezlcd`.

Target platform: **Raspberry Pi 5** (RP1 SPI/GPIO). Derived from the WSPico
reference (Pico W); the ST7735R init sequence is ported from its `LCD_1in8.c`.

## How it works

| Piece | Role |
|-------|------|
| `display.c` | Self-contained SPI client. Borrows the SPI controller from the spidev node, frees the chip-select, instantiates its own `spi_device`, drives DC/RST/BL via a runtime gpiod lookup table, and runs the ST7735R bring-up. |
| `device_file.c` | blk-mq block device. The 40 KiB framebuffer is the backing store; `queue_rq` (run under `BLK_MQ_F_BLOCKING`) copies request data into the framebuffer and pushes a full frame over SPI on writes. |
| `main.c` | Module init/exit. |
| `img2lcd.py` | Userspace helper: convert any image to 160×128 big-endian RGB565. |

Geometry: `160 * 128 * 2 = 40960` bytes = **80 sectors** of 512 bytes.

## Wiring (BCM numbering, defaults)

| LCD | Pi 5 GPIO |
|-----|-----------|
| DIN (MOSI) | GPIO10 (SPI0 MOSI) |
| CLK | GPIO11 (SPI0 SCLK) |
| CS  | GPIO8 (SPI0 CE0) — handled by the SPI core |
| DC  | GPIO25 |
| RST | GPIO27 |
| BL  | GPIO24 |
| VCC | 3V3 · GND → GND |

Enable SPI first (you already did): `dtparam=spi=on` in `/boot/firmware/config.txt`.

## Build & load

```sh
make                       # builds strezikozin-module.ko (needs kernel headers)
sudo make load             # insmod
# override wiring without recompiling, e.g.:
# sudo insmod ./strezikozin-module.ko gpio_dc=25 gpio_rst=27 gpio_bl=24 \
#       gpiochip=pinctrl-rp1 spi_speed_hz=24000000
ls -l /dev/strezlcd
sudo make unload           # rmmod
```

Module parameters (all `0444`): `spi_bus` (0), `spi_cs` (0), `spi_speed_hz`
(24 MHz), `gpiochip` (`pinctrl-rp1`), `gpio_dc` (25), `gpio_rst` (27),
`gpio_bl` (24, use `-1` if the backlight is hard-wired).

> The `gpiochip` param is the chip **label**, not the `/dev/gpiochipN` name.
> Confirm yours with `gpiodetect` or `cat /sys/class/gpio/gpiochip*/label`.

## Show an image

```sh
pip install pillow
sudo ./img2lcd.py photo.jpg /dev/strezlcd      # convert + upload in one go
```

Or do the steps separately:

```sh
./img2lcd.py photo.jpg frame.rgb565            # 40960-byte raw RGB565
sudo dd if=frame.rgb565 of=/dev/strezlcd        # upload
```

Read the current framebuffer back:

```sh
sudo dd if=/dev/strezlcd of=current.rgb565
```

## Notes / caveats

- Freeing CE0 means the `spidev0.0` node disappears while the module is loaded;
  it returns after `rmmod` + re-probe (or reboot).
- Image format is **big-endian RGB565**, 160×128, row-major — exactly what
  `img2lcd.py` emits. Short writes update only the sectors touched.
- Verified against the 6.6 kernel API surface (matches Raspberry Pi OS 6.6.x).
