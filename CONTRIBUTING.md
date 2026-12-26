# Contributing

Thanks for wanting to help. Bug reports, fixes and new features are all welcome.
There is no contributor agreement to sign: under section 5 of the Apache Licence
2.0, anything you submit for inclusion is covered by the project's own licence.

## Reporting a bug

Open an issue and include the STM32 you are using, the timer and channel, the
timer clock and the Prescaler and Counter Period CubeMX has, the DMA settings
(data widths, mode, FIFO), the LED chip and how many there are, the error value
you got back, and the smallest piece of code that shows the problem. A picture
from a logic analyser on the data line says more than anything else.

## Making a change

1. Add or update a test in `test/test_ws28xx.c` that fails before your change and
   passes after it. The tests have a timer and a DMA of their own, which keep the
   time each frame takes, so they see a frame that starts too early, a reset that
   is too short, and every bit that goes out. If a change cannot be covered by a
   test, say why in the pull request.
2. Run the tests:

   ```bash
   python test/run_tests.py
   ```

   The suite is built once for each colour order, and for other times, so every
   setting of `ws28xx_config.h` is tested.

3. Match the existing code style. The short version: 4 spaces and no tabs, Allman
   braces, `snake_case`, every file scope name prefixed with `ws28xx_`, a Doxygen
   block on every public function, section banners at 103 columns, and comments
   in plain 7-bit ASCII with no em dashes. A `.clang-format` in the project root
   handles the mechanical parts:

   ```bash
   clang-format -i src/ws28xx.c src/ws28xx.h
   ```

4. Keep the layers apart. `src/ws28xx.h` includes only the standard headers and
   `main.h`, for the HAL's timer, its DMA and `HAL_GetTick()`. Nothing RTOS
   specific belongs here. That is what lets the tests replace all of them on a PC.

## What CI checks

Every pull request runs two jobs, and both must be green:

- the full test suite on Ubuntu, with `-Wall -Wextra -Wpedantic -Werror -Wundef`
- a cross compile of `src/ws28xx.c` for Cortex-M0, M0+, M4, M7 and M33 with the
  same warning settings

Warnings are errors, so a build that warns will not merge.

## Questions

Open an issue, or reach me at nima.askari@gmail.com.
