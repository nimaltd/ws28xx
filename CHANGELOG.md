# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project follows [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [4.0.0] - 2026-12-16

Written anew. The [README](README.md) lists every old call with its new one, under
"Coming from version 3".

### Changed

- **The bit time is the timer's period, set in CubeMX.** `WS28XX_Init()` took the
  timer's clock in MHz and set the prescaler and period itself, and which clock to
  give it was not clear (issue #2). Now nothing about clocks is passed: the README
  has the Counter Period for each timer clock.
- **The high of a 0 is 0.3 us and the high of a 1 is 0.7 us**, inside the datasheet
  of every chip in the name. Version 3 had 0.4 and 0.8 us, over the most the WS2815
  and today's WS2812B take for a 0 (0.38 us), and over the most the WS2811 and the
  SK6812 take for a 1 (0.75 us).
- **The memory is yours**, `WS28XX_SIZE(count)` bytes given to `ws28xx_init()`. Every
  handle had room for `WS28XX_PIXEL_MAX` LEDs, so a short strip beside a long one
  took as much RAM.
- **The colour order is given to `ws28xx_init()`**, one of all six, so strips that
  differ can be used together. It was one setting for all, with three orders.
- One `ws28xx_set()` for a colour, `0xRRGGBB` or `WS28XX_RGB(r, g, b)`, with
  `WS28XX_RGB565()` for 16 bit colours. The five `WS28XX_SetPixel_` functions are gone.
- The brightness is `ws28xx_brightness()` for the whole strip, applied when the frame
  is made, so the colours keep their values. The `_RGBW_` functions only scaled one
  colour, and had nothing to do with RGBW LEDs.
- The gamma curve is always on, as it was by default, and keeps a dim colour lit: 1
  to 21 went out as 0 before.
- Errors are a `ws28xx_err_t`, not a `bool`.
- The licence is Apache 2.0. It was GPL or commercial.

### Fixed

- **A frame could start before the last one was out.** `WS28XX_Update()` wrote the
  new bits over the ones the DMA was still sending, then failed. `ws28xx_show()`
  waits for the last frame first.
- **Frames could follow each other with no reset between**, so the LEDs never took
  them. Now there are at least 280 us of low after every frame.
- **An interrupt during `WS28XX_Update()` could let out a bit of the wrong length**
  (issue #3). The counter now stands still while the HAL sets the DMA up.
- `ws28xx_init()` holds the line low for the reset, then switches every LED off.
  Version 3 sent a frame of zeros as long as the number of LEDs, and the LEDs kept
  what they had.

### Removed

- `NimaLTD.I-CUBE-WS28XX_conf.h` and every setting in it, and the STM32CubeMX pack.
- The RTOS setting. Nothing in the library waits on an RTOS.
- The `COLOR_RGB565_` and `COLOR_RGB888_` names. The numbers are the colours:
  `COLOR_RGB888_ORANGE` is `0xFFA500`.

### Added

- `ws28xx_fill()`, for every LED at once.
- `WS28XX_ERR_DMA`, when a frame never ends: no DMA interrupt, or circular DMA.
- Unit tests over a timer and DMA of their own, with CI on every commit.
- `libnima.yml`, so [libNIMA](https://github.com/nimaltd/libNIMA) can install it.
- A `CMakeLists.txt` for a project that does not use libNIMA.
