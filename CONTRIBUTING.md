# Contributing

Thanks for wanting to help. Bug reports, fixes and new features are all welcome.
There is no contributor agreement to sign: under section 5 of the Apache Licence
2.0, anything you submit for inclusion is covered by the project's own licence.

## Reporting a bug

Open an issue and include the STM32 you are using, the module and the chip on it,
your `lora_config.h`, the SPI's settings in CubeMX, the error value you got back, and
the smallest piece of code that shows the problem. If two nodes do not hear each
other, `rssi` and `snr` of a message, and how far apart they are. A picture from a
logic analyser on SCK, MOSI, MISO, the chip select and BUSY says more than anything
else about a chip that does not answer. Leave your key out.

## Making a change

1. Add or update a test in `test/` that fails before your change and passes after it.
   The tests have five nodes, each with a chip of its own that keeps to its
   datasheet, on a radio channel where packets take time and destroy each other. So
   they see a packet that was lost, an answer that came too late, two relays that
   speak at once, and a command a chip does not know. If a change cannot be covered
   by a test, say why in the pull request.
2. Run the tests:

   ```bash
   python test/run_tests.py
   ```

   The suite is built once for each chip and for the settings that change what it
   does, listed in `test/CMakeLists.txt`.

3. Match the existing code style. The short version: 4 spaces and no tabs, Allman
   braces, `snake_case`, every file scope name prefixed with `lora_`, a Doxygen
   block on every public function, section banners at 103 columns, and comments
   in plain 7-bit ASCII with no em dashes. A `.clang-format` in the project root
   handles the mechanical parts:

   ```bash
   clang-format -i src/*.c src/*.h
   ```

4. Keep the layers apart. A chip's file knows its commands, and nothing of messages.
   `lora.c` knows when to listen and when to send, and no chip. `lora_net.c` knows
   nodes, answers and relays, and no radio. They meet in `lora_priv.h`. Only
   `lora_bus.c` calls the HAL's SPI and pins. That is what lets a new chip be one
   new file.

## What CI checks

Every pull request runs two jobs, and both must be green:

- the full test suite on Ubuntu, with `-Wall -Wextra -Wpedantic -Werror -Wundef`
- a cross compile for Cortex-M0, M0+, M4, M7 and M33, for every RTOS osal knows, and
  for every chip with and without the network and the key, with the same settings

Warnings are errors, so a build that warns will not merge.

## Questions

Open an issue, or reach me at nima.askari@gmail.com.
