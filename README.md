# 🌈 ws28

[![CI](https://github.com/nimaltd/ws28/actions/workflows/ci.yml/badge.svg)](https://github.com/nimaltd/ws28/actions/workflows/ci.yml)
[![Stars](https://img.shields.io/github/stars/nimaltd/ws28?style=social)](https://github.com/nimaltd/ws28)
[![License](https://img.shields.io/badge/license-Apache--2.0-blue)](LICENSE.md)

A driver for WS2811, WS2812, WS2812B, WS2813, WS2815 and SK6812 LED strips, written in C for the STM32 HAL.

One timer channel in PWM and its DMA send the bits, so the CPU is free while they go out, and an interrupt cannot make a bit too long. It works on any STM32 family, bare metal or with an RTOS.

---

## ✨ What you get

- `ws28_set()` and `ws28_fill()` for the colours, and `ws28_show()` to send them
- `ws28_show_nb()` for a loop that must not wait: it sends if the strip is ready, and says `WS28_ERR_BUSY` at once if not
- One timing for all of these chips, as it ships: the high of a 0 and of a 1 fit all of their datasheets
- The timer set up from its clock by `ws28_init()`, so CubeMX needs no prescaler or period worked out
- All six colour orders
- A brightness for the whole strip, and a gamma curve, so 128 looks half as bright as 255 and fades look even
- Every frame waits for the last one and the reset after it, so none is lost or cut short
- Several strips, each with as many LEDs as it has, 1 to 2730
- Five settings, in `ws28_config.h`: the colour order, the times of a bit in ns, and the reset. An update keeps them
- Small: 1 KB of flash, and 27 bytes of RAM for each LED, 51 on an F2, F4, F7 or H7, in memory you give it
- Unit tested on every commit

---

## 📁 Layout

```
src/    ws28.h, ws28.c, ws28_config.h, ws28_version.h
test/   host unit tests, run on a PC
```

Installed into a project, the code keeps its `src/` folder, with your `ws28_config.h` beside `ws28.h`, and the README, changelog and licence files around it. There is no `test/`: the section below about the tests refers to this repository, not to an installed copy.

`ws28_version.h` is for code that needs to know the version: `#if WS28_VERSION >= WS28_VERSION_OF(4, 0, 0)`, or `WS28_VERSION_STRING` to print it.

---

## ⚙️ Installing it

[libNIMA](https://github.com/nimaltd/libNIMA) copies the library into your project, `ws28_config.h` included, and adds it to your CMake, STM32CubeIDE, Keil, IAR or Makefile project for you. Your project file is backed up first.

Get it once per machine from [its releases page](https://github.com/nimaltd/libNIMA/releases/latest): the installer for Windows, macOS or Linux, which puts the `libnima` command on your PATH as well.

Then, from the root of your STM32 project:

```bash
libnima nimaltd/ws28
```

ws28 waits through [osal](https://github.com/nimaltd/osal), so with an RTOS the wait sleeps and other threads run. libNIMA puts osal in first, and asks for its folder like any library. If another library already brought osal into your project, that copy is kept and nothing is asked.

### From a downloaded zip

Downloaded this repository with **Code**, **Download ZIP**? Give libNIMA the zip in place of `nimaltd/ws28`, with no need to unpack it:

```bash
libnima D:/Downloads/ws28-main.zip
```

Only the files the library needs are copied into your project, and the zip is left alone. An unpacked folder works the same way. On a machine with no internet, give it the osal zip as well, `libnima D:/Downloads/ws28-main.zip D:/Downloads/osal-main.zip`, so it does not try to fetch osal. [libNIMA's README](https://github.com/nimaltd/libNIMA#using-it) has every option, and how to install on a machine with no internet at all.

### Updating, and pinning a version

Run the same command again. Every file is replaced, and your settings in `ws28_config.h` are kept: whatever is between `USER CODE BEGIN WS28_CONFIGURATION` and `USER CODE END WS28_CONFIGURATION`. Anything you changed outside those lines is saved to a `.bak` file first. osal is updated only when ws28 needs a newer one, and your `osal_config.h` is kept the same way.

By default you get the newest code on `main`. To hold a project on one version, add `--ref` with a commit:

```bash
libnima nimaltd/ws28 --ref 5f899a9
```

### Or copy the files in by hand

1. Copy `src/ws28.h`, `src/ws28_config.h` and `src/ws28_version.h` into your project's `Core/Inc`
2. Copy `src/ws28.c` into your project's `Core/Src`
3. Copy every header in the `src` folder of [osal](https://github.com/nimaltd/osal) into `Core/Inc`

### Or add the whole repository to a CMake build

If you keep this repository as a submodule rather than installing it:

```cmake
add_subdirectory(osal)     # ws28 needs it, and links it for you
add_subdirectory(ws28)
target_link_libraries(${CMAKE_PROJECT_NAME} nimaltd::ws28)
```

`target_link_libraries` has no `PRIVATE` on purpose. CubeMX links your application without one, and CMake refuses to mix the two forms on one target.

The target is INTERFACE, the same kind `libnima` writes: the sources compile as part of your own target, so they find `main.h` and the HAL with your include paths and defines.

---

## 🔌 Wiring and CubeMX

| Strip | Goes to |
|---|---|
| GND | Ground, shared with the MCU |
| 5 V, or 12 V for a WS2811 or WS2815 strip, or 3.3 V to 5.3 V for a WS2812B V6 | Its own supply, strong enough for every LED at full white |
| DIN | The pin of the timer channel, through a resistor of 330 ohm near the strip |

A strip on 5 V wants 3.5 V for a high, 0.7 of its supply, and an STM32 gives 3.3 V. Most strips take it all the same. For one that does not, put a 74AHCT125 between, on 5 V.

The WS2812B V6 needs no level shifter. It takes a high from 0.55 of its supply, 2.75 V on 5 V, so the 3.3 V of an STM32 is well above it. It also runs on a 3.3 V supply with the same colours, and its DIN and DOUT can be swapped, so a strip of it can be fed from either end.

In CubeMX, for one timer:

1. **Clock Source**: Internal Clock. The channel wired to the strip: **PWM Generation CHx**
2. **Parameter Settings**: Counter Mode Up, PWM mode 1, Pulse 0. The Prescaler and the Counter Period can stay as they are: `ws28_init()` sets them
3. **DMA Settings**: **Add** the request of that channel, `TIMx_CHy`. Direction **Memory To Peripheral**, Mode **Normal**, **Increment Address** for the memory only, Data Width **Byte** for the memory and **Word** for the peripheral
4. On an F2, F4, F7 or H7: Data Width **Half Word** for both, and any timer but TIM2 and TIM5. **Use Fifo** stays off
5. On an H5, H7RS, N6, U3, U5 or WBA, which have a GPDMA: a channel with the request `TIMx_CHy` in **Standard Request Mode**, Direction **Memory To Peripheral**, only the source address incremented, source **Byte** and destination **Word**. CubeMX starts with the other direction, no increment and Byte for both: change them
6. **NVIC**: the DMA interrupt is on, CubeMX does it by itself. Leave it on: a frame ends there

Then `ws28_init()` wants the timer's clock in MHz. It is in CubeMX's Clock Configuration, as "APB1 Timer clocks" or "APB2 Timer clocks", whichever bus your timer is on: the datasheet's block diagram says which. On most families TIM1, TIM8 and TIM15 to TIM17 are on APB2, and TIM2 to TIM7 on APB1. A family with one APB, such as the F0, G0 or C0, has one number for every timer.

For TIM3 on an F401 at 84 MHz, APB1 Timer clocks is 84, and `ws28_init(&strip, &htim3, 84, TIM_CHANNEL_1, memory, 60)` sets the Prescaler to 0 and the Counter Period to 104: 105 counts of 11.9 ns make a bit of 1.25 us. A 0 is high for 25 counts, 298 ns, and a 1 for 59, 702 ns. Any clock from 8 MHz up will do. Over 364 MHz it divides the clock by the prescaler as well.

The peripheral is **Word** so that a 32 bit timer, such as TIM2 or TIM5, gets the right value: a half word is written into both halves of a 32 bit register. A 16 bit timer takes a half word as well.

The DMA of an F2, F4, F7 or H7 is another kind. It does not widen a byte: its FIFO puts four of them into one word, and the timer gets nonsense. So there both widths are the same, a half word, and the library keeps two bytes for each bit in place of one. That leaves out their 32 bit timers, TIM2 and TIM5.

`ws28_init()` checks the direction, the increment and the widths, and returns `WS28_ERR_INVALID` when one does not fit.

On an F7 or H7 with the data cache on, the DMA and the CPU can see different copies of the memory. Keep the strip's memory where the cache does not reach, or turn the cache off. On an H7, DMA1 and DMA2 cannot reach the DTCM RAM at `0x20000000`, so keep it in AXI SRAM at `0x24000000` or higher.

---

## 🚀 Getting started

```c
#include "ws28.h"

#define LEDS 60

ws28_t strip;
uint8_t  strip_memory[WS28_SIZE(LEDS)];

int main(void)
{
    /* ... HAL init, MX_DMA_Init(), MX_TIM3_Init() ... */

    ws28_init(&strip, &htim3, 84, TIM_CHANNEL_1, strip_memory, LEDS);  /* TIM3 at 84 MHz */

    while (1)
    {
        for (uint16_t i = 0; i < LEDS; i++)
        {
            ws28_fill(&strip, 0);
            ws28_set(&strip, i, 0xFF8000);    /* orange, 0xRRGGBB */
            ws28_show(&strip);
            HAL_Delay(20);
        }
    }
}
```

Every call returns `WS28_ERR_NONE` when it worked, which is 0. So check for it by name: `if (ws28_show(...))` would mean "if it failed".

`ws28_init()` holds the line low for the reset first, then switches every LED off. It takes a few ms.

### Colours

A colour is `0xRRGGBB`, the way the web writes it, or made from its parts:

```c
ws28_set(&strip, 0, 0x00FF00);                    /* green */
ws28_set(&strip, 1, WS28_RGB(255, 128, 0));     /* orange */
ws28_set(&strip, 2, WS28_RGB565(0xF81F));       /* magenta, as a small display has it */
```

LED 0 is the one nearest the MCU. The strip shows the colours with the next `ws28_show()`, and they can change at any time, also while a frame goes out: that one keeps what it had.

`WS28_ORDER` in `ws28_config.h` is the order the strips take red, green and blue in. It is the same for every strip of the project:

| Order | For |
|---|---|
| `WS28_ORDER_GRB` | WS2812, WS2812B, WS2813, WS2815, SK6812 |
| `WS28_ORDER_RGB` | Most WS2811 |
| `WS28_ORDER_BRG`, `_BGR`, `_RBG`, `_GBR` | Strips made another way. Show red: what lights up says which |

### Brightness

```c
ws28_brightness(&strip, 64);
```

0 is off and 255 is full, where `ws28_init()` starts. It counts from the next `ws28_show()`, for the whole strip, and the colours keep their values, so it can go up again with nothing lost.

Brightness and colours go through a gamma curve, the way a screen shows them. An LED gives light in step with its value, but the eye sees much more change at the low end, so 128 is sent as 55, which looks half as bright as 255. A dim colour is never sent as 0: anything that is not 0 lights the LED at least a little.

### Settings

`ws28_config.h` has them, between its USER CODE markers:

| Setting | As it ships | What it is |
|---|---|---|
| `WS28_ORDER` | `WS28_ORDER_GRB` | The colour order, see above |
| `WS28_BIT_NS` | 1250 | A bit, in ns |
| `WS28_ZERO_NS` | 300 | How long the line is high for a 0 |
| `WS28_ONE_NS` | 700 | How long the line is high for a 1 |
| `WS28_RESET_US` | 280 | The low after a frame that makes the LEDs show it, in us |

The times as they ship suit every chip above: the high of a 0 is 250 to 380 ns in all of their datasheets, and the high of a 1 650 to 750 ns. The WS2812B V6 takes 220 to 380 ns and 580 ns to 1 us. A WS2811 wired for its slow speed takes 2500, 500 and 1200. Each time comes out to the nearest timer count, which is 125 ns or less, so within 63 ns. `ws28_init()` refuses a clock too slow to keep the three apart.

### How long it takes

With the settings as they ship, a frame takes 30 us for each LED, 1.8 ms for 60 and 9 ms for 300. `ws28_show()` returns once the DMA has it, and the CPU is free while it goes out.

`ws28_show()` waits first, but only while the last frame and the reset after it are not over: up to 3 ms for a strip of 30 LEDs, and 1 ms more for each 33 after that. A loop that calls it as fast as it can sends 250 frames a second to 60 LEDs, much more than the eye can tell.

A loop with more to do than the strip calls `ws28_show_nb()` in its place, which never waits. When the strip is ready it sends, just as `ws28_show()` would. When not, it returns `WS28_ERR_BUSY` at once, and the loop goes on to its other work and tries again on its next turn:

```c
while (1)
{
    read_buttons();                              /* the rest of the loop */
    ws28_set(&strip, 0, colour_now());         /* the colours can change at any time */
    if (ws28_show_nb(&strip) == WS28_ERR_NONE)
    {
        /* this frame went out, with the colours set last */
    }
}
```

`WS28_ERR_BUSY` is no error, only "not yet". Any other value is, as from `ws28_show()`.

The reset is the low that makes the LEDs show what they got: at least `WS28_RESET_US`, 280 us as it ships, which is what the WS2812B of today, the WS2813 and the WS2815 want. The first WS2812 and the WS2811 take 50, and a short strip then shows more frames a second.

### With an RTOS

The RTOS setting lives in your `osal_config.h`, where every NimaLTD library that uses osal reads it: `OSAL_RTOS_NONE` for bare metal, `OSAL_RTOS_CMSIS_V1` or `OSAL_RTOS_CMSIS_V2` for FreeRTOS through that CMSIS-RTOS interface, the one CubeMX asked for, or `OSAL_RTOS_THREADX`.

With an RTOS, `ws28_show()` sleeps a tick at a time while it waits, so every other thread runs. Bare metal it asks again at once, so the frame goes out the moment it may. `ws28_show_nb()` never waits either way.

With an RTOS, call `ws28_init()` and the rest from a thread, once the RTOS has started. Not in `main()` before `osKernelStart()` or `MX_ThreadX_Init()`: `ws28_init()` waits for its first frames, and the RTOS cannot sleep yet.

A strip is for one thread at a time, or for the super loop. Not from an interrupt: the wait counts on `HAL_GetTick()`.

### Several strips

Each has a `ws28_t`, its memory, and **a timer of its own**, and all take the same colour order and times. Two strips on two channels of one timer do not work: a frame for one stops the counter for a moment, and the other's frame with it.

### Memory

`WS28_SIZE(count)` bytes: 3 for each LED's colour, 24 for its bits as the timer takes them, and 4 more. 1624 bytes for 60 LEDs, 8104 for 300. On an F2, F4, F7 or H7 the bits take 48, and 9 more: 3069 bytes for 60 LEDs, 15309 for 300. The `ws28_t` is 36 bytes on top.

---

## 🧰 API

| Function | What it does |
|---|---|
| `ws28_err_t ws28_init(ws28_t *handle, TIM_HandleTypeDef *htim, uint16_t mhz, uint32_t channel, uint8_t *memory, uint16_t count)` | Set up a strip, with the timer's clock in MHz, and switch every LED off. Call it once for each |
| `ws28_err_t ws28_set(ws28_t *handle, uint16_t index, uint32_t color)` | Give one LED a colour |
| `ws28_err_t ws28_fill(ws28_t *handle, uint32_t color)` | Give every LED the same colour. 0 for all off |
| `ws28_err_t ws28_brightness(ws28_t *handle, uint8_t level)` | 0 for off to 255 |
| `ws28_err_t ws28_show(ws28_t *handle)` | Send the colours to the strip, once the last frame and its reset are over |
| `ws28_err_t ws28_show_nb(ws28_t *handle)` | Send the colours if the strip is ready, and never wait |

| Macro | What it is |
|---|---|
| `WS28_SIZE(count)` | The bytes of memory a strip of `count` LEDs needs |
| `WS28_RGB(red, green, blue)` | A colour from its parts, 0 to 255 each |
| `WS28_RGB565(color)` | A colour from 16 bit RGB565 |
| `WS28_MAX` | The most LEDs one strip can have, 2730 |

| Error | Means |
|---|---|
| `WS28_ERR_NONE` | Done |
| `WS28_ERR_INVALID` | A handle that is not set up, an LED the strip has not, or from `ws28_init()`: a channel that is not 1 to 4, a clock under 8 MHz or too slow for the times in `ws28_config.h`, a channel with no DMA or with the wrong Direction, Increment Address or Data Width, TIM2 or TIM5 on an F2, F4, F7 or H7, or 0 or more than 2730 LEDs |
| `WS28_ERR_HAL` | `HAL_TIM_PWM_Start_DMA()` refused, as when your code started the channel as well |
| `WS28_ERR_DMA` | The last frame never ended: the DMA interrupt is off, or the DMA is circular |
| `WS28_ERR_BUSY` | From `ws28_show_nb()` only: the last frame or its reset is not over yet. Try again later |

A `NULL` pointer is a bug in the calling code, so it is not returned as an error: `assert_param()` stops at it, the way the HAL does. That needs **Enable Full Assert** in CubeMX (Project Manager, Code Generator), which defines `USE_FULL_ASSERT`. Turn it on while developing, and a `NULL` lands in `assert_failed()` with the file and line. Without it, nothing checks.

---

## 🧪 Running the tests

The tests run on your PC, not on hardware. They have a timer and a DMA of their own, which keep the time each frame takes and look at every bit that goes out: every order, the gamma and the brightness, the timer set for every clock from 0 to 1000 MHz against a model of its own, a frame started at any point of a ms, a DMA that never ends, a frame that must not start before the last one and its reset are over, and `ws28_show_nb()`, which must never wait. The wait is tested both as with an RTOS and as bare metal. The suite is built once for each order and for other times, a slow WS2811 among them. You need cmake and any C compiler, nothing else: [Unity](https://github.com/ThrowTheSwitch/Unity) is vendored into `test/unity/`, so there is nothing to install.

One command does everything:

```bash
python test/run_tests.py
```

It configures, builds and runs the suite, then tells you plainly whether it passed. Add `--clean` to start from an empty build folder.

If you prefer doing it by hand:

```bash
cmake -S test -B test/build
cmake --build test/build
ctest --test-dir test/build --output-on-failure
```

---

## ⬆️ Coming from ws28xx 4.0.0

This library was called `ws28xx` until 2027. Only the names changed: `ws28xx_` is now `ws28_`, and `WS28XX_` is `WS28_`. Take the old one out first, or a project has both:

```bash
libnima --uninstall ws28xx
libnima nimaltd/ws28
```

Then replace the two prefixes in your code. What you had changed in `ws28xx_config.h` is saved beside it in a `.bak` file. Put it into `ws28_config.h` under the new names.

---

## ⬆️ Coming from version 3

Version 3 is kept as the release [v3.0.1](https://github.com/nimaltd/ws28/releases/tag/v3.0.1), for a project that stays on it.

| Was | Is now |
|---|---|
| `WS28XX_HandleTypeDef` | `ws28_t`, and `uint8_t memory[WS28_SIZE(count)]` beside it |
| `WS28XX_Init(&h, &htim3, 72, TIM_CHANNEL_1, 60)` | `ws28_init(&h, &htim3, 72, TIM_CHANNEL_1, memory, 60)`, the same clock as before |
| `WS28XX_SetPixel_RGB(&h, i, r, g, b)` | `ws28_set(&h, i, WS28_RGB(r, g, b))` |
| `WS28XX_SetPixel_RGB_888(&h, i, color)` | `ws28_set(&h, i, color)` |
| `WS28XX_SetPixel_RGB_565(&h, i, color)` | `ws28_set(&h, i, WS28_RGB565(color))` |
| `WS28XX_SetPixel_RGBW_888()` and `_RGBW_565()` | `ws28_set()`, and `ws28_brightness()` for the whole strip |
| `WS28XX_Update(&h)` | `ws28_show(&h)` |
| `COLOR_RGB888_ORANGE` and the others | The number itself, `0xFFA500` |
| `NimaLTD.I-CUBE-WS28XX_conf.h` | `ws28_config.h`. The CubeMX pack is gone: install with libNIMA |
| `WS28XX_PIXEL_MAX` | The `count` given to `ws28_init()` |
| `WS28XX_PULSE_LENGTH_NS`, `_0_NS`, `_1_NS` | `WS28_BIT_NS`, `WS28_ZERO_NS` and `WS28_ONE_NS`, now 300 and 700 for every chip |
| `WS28XX_ORDER` | `WS28_ORDER` in `ws28_config.h`, as before |
| `WS28XX_GAMMA` | Always on, as it was by default |
| `WS28XX_RTOS` | `OSAL_RTOS` in `osal_config.h`, of [osal](https://github.com/nimaltd/osal), which libNIMA installs with ws28 |
| A `bool` from every function | A `ws28_err_t`, where 0 means done |

In CubeMX, the timer and the DMA can stay as they were. The DMA's data widths, byte and half word, do on a 16 bit timer. On an F2, F4, F7 or H7 both have to be half word now.

The [changelog](CHANGELOG.md) lists what is fixed.

---

## 🛠️ Troubleshooting

**`WS28_ERR_INVALID` from `ws28_init()`.** Most likely the channel has no DMA or a wrong one, so look at DMA Settings in CubeMX. The direction is Memory To Peripheral, and CubeMX starts with the other one. The address in memory is incremented. The widths are byte for the memory and word for the peripheral, or half word for both on an F2, F4, F7 or H7, where TIM2 and TIM5 do not work. Then at the clock: the timer's own, in MHz, not the CPU's.

**`WS28_ERR_DMA`.** The DMA interrupt is off in NVIC, or the DMA's Mode is Circular. It has to be Normal.

**`WS28_ERR_HAL`.** Something else started the channel, such as a `HAL_TIM_PWM_Start()` in your code. ws28 starts it itself.

**No error, and nothing lights up, or every LED is white.** Older CubeMX versions call `MX_DMA_Init()` after the timer's init, which leaves the DMA dead: move it up, before `MX_TIMx_Init()`.

**Red and green are the wrong way round.** `WS28_ORDER` in `ws28_config.h`: `WS28_ORDER_RGB` in place of `WS28_ORDER_GRB`, or the other way.

**The first LED flickers, or shows nonsense.** Ground shared with the MCU, the 330 ohm resistor near the strip, and a level shifter for a strip that wants 3.5 V. A WS2812B V6 does not.

**The far end of a long strip goes yellow or red.** The strip's own wires drop the voltage. Feed the supply in at both ends, or every 100 LEDs or so.

---

## 🤝 Contributing

Bug reports and pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md) for the style rules and how to run the tests. Nothing to sign, just open a pull request.

---

## 💖 Support

I write these libraries in my own time and give them away, because good tools should be easy to get. If this one saved you an afternoon, there are two things that genuinely help:

**⭐ Star the repo.** It costs you one click, it helps other engineers find the library, and it is the main reason I keep going.

**☕ [Buy me a coffee on Ko-fi](https://ko-fi.com/nimaltd).** Any amount is a real motivation to keep writing, documenting and maintaining this work.

[![GitHub](https://img.shields.io/badge/GitHub-Follow-black?style=for-the-badge&logo=github)](https://github.com/NimaLTD)
[![YouTube](https://img.shields.io/badge/YouTube-Subscribe-red?style=for-the-badge&logo=youtube)](https://youtube.com/@nimaltd)
[![Instagram](https://img.shields.io/badge/Instagram-Follow-purple?style=for-the-badge&logo=instagram)](https://instagram.com/github.nimaltd)
[![LinkedIn](https://img.shields.io/badge/LinkedIn-Connect-blue?style=for-the-badge&logo=linkedin)](https://linkedin.com/in/nimaltd)
[![Email](https://img.shields.io/badge/Email-Contact-red?style=for-the-badge&logo=gmail)](mailto:nima.askari@gmail.com)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-Support-orange?style=for-the-badge&logo=ko-fi)](https://ko-fi.com/nimaltd)

---

## 📜 License

Apache License 2.0. See [LICENSE.md](LICENSE.md).

You are free to use this in commercial and closed source products. What the license asks in return is that you keep the copyright notice and pass along the [NOTICE](NOTICE) file, so the credit travels with the code.

The test folder vendors [Unity](https://github.com/ThrowTheSwitch/Unity) under its own MIT license, kept in [test/unity/LICENSE.txt](test/unity/LICENSE.txt). It is only used for testing and is not part of what you flash to a device.
