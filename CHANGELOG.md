# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project follows [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [4.0.0] - 2026-12-16

Written anew. The [README](README.md) lists every old call with its new one, under
"Coming from version 3".

### Changed

- **The library is called `ws28`**, since 2027-01-01. It was `ws28xx`, and only the
  names are different: `ws28xx_` is `ws28_`, and `WS28XX_` is `WS28_`.
- **The clock `ws28_init()` takes is the timer's own, said plainly.** Which clock
  to give `WS28XX_Init()` was not clear (issue #2). The README says where CubeMX
  shows it, "APB1 Timer clocks" or "APB2 Timer clocks", with an example, and each
  strip takes its own, so timers on two buses can drive two strips. The prescaler
  is used only where it must be, over 364 MHz, and a clock under 8 MHz is refused.
- **The high of a 0 is 0.3 us and the high of a 1 is 0.7 us** as `ws28_config.h`
  ships, inside the datasheet of every one of these chips. Version 3 had 0.4 and
  0.8 us, over the most the WS2815 and today's WS2812B take for a 0 (0.38 us), and
  over the most the WS2811 and the SK6812 take for a 1 (0.75 us).
- **The memory is yours**, `WS28_SIZE(count)` bytes given to `ws28_init()`. Every
  handle had room for `WS28XX_PIXEL_MAX` LEDs, so a short strip beside a long one
  took as much RAM.
- **All six colour orders.** `WS28XX_ORDER` had three.
- The settings are in `ws28_config.h`: the order, the times of a bit in ns and the
  reset in us. libNIMA keeps them when it updates the library.
- One `ws28_set()` for a colour, `0xRRGGBB` or `WS28_RGB(r, g, b)`, with
  `WS28_RGB565()` for 16 bit colours. The five `WS28XX_SetPixel_` functions are gone.
- The brightness is `ws28_brightness()` for the whole strip, applied when the frame
  is made, so the colours keep their values. The `_RGBW_` functions only scaled one
  colour, and had nothing to do with RGBW LEDs.
- The gamma curve is always on, as it was by default, and keeps a dim colour lit: 1
  to 21 went out as 0 before.
- Errors are a `ws28_err_t`, not a `bool`.
- Everything in a `ws28_t` is the library's own, and is in its member `priv` now.
- The licence is Apache 2.0. It was GPL or commercial.

### Fixed

- **A frame could start before the last one was out.** `WS28XX_Update()` wrote the
  new bits over the ones the DMA was still sending, then failed. `ws28_show()`
  waits for the last frame first.
- **Frames could follow each other with no reset between**, so the LEDs never took
  them. Now there are at least `WS28_RESET_US` of low after every frame, 280 us as
  it ships, counted with the bit as long as the timer really makes it.
- **An interrupt during `WS28XX_Update()` could let out a bit of the wrong length**
  (issue #3). The counter now stands still while the HAL sets the DMA up.
- `ws28_init()` holds the line low for the reset, then switches every LED off.
  Version 3 sent a frame of zeros as long as the number of LEDs, and the LEDs kept
  what they had.

### Removed

- `NimaLTD.I-CUBE-WS28XX_conf.h`, for `ws28_config.h`, and the STM32CubeMX pack.
- `WS28XX_PIXEL_MAX`, for the count given to `ws28_init()`, and `WS28XX_GAMMA`.
- `WS28XX_RTOS`. The RTOS is set once for every library, as `OSAL_RTOS` in the
  `osal_config.h` of [osal](https://github.com/nimaltd/osal).
- The `COLOR_RGB565_` and `COLOR_RGB888_` names. The numbers are the colours:
  `COLOR_RGB888_ORANGE` is `0xFFA500`.

### Added

- `ws28_fill()`, for every LED at once.
- `ws28_show_nb()`, for a loop that must not wait: it sends if the last frame and
  its reset are over, and returns `WS28_ERR_BUSY` at once if not.
- With an RTOS, `ws28_show()` sleeps a tick at a time while it waits, through
  osal, so every other thread runs. Bare metal it asks again at once.
- `WS28_ERR_DMA`, when a frame never ends: no DMA interrupt, or circular DMA.
- Unit tests over a timer and DMA of their own, with CI on every commit.
- `libnima.yml`, so [libNIMA](https://github.com/nimaltd/libNIMA) can install it.
- A `CMakeLists.txt` for a project that does not use libNIMA.
