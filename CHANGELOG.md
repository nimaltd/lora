# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project follows [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [2.0.0] - 2026-12-27

Written anew, and nothing of 1.0.0 is left: no name, no file and no call is the
same. This repository was called `sx1278`, and its library worked with that chip
only. It is kept as the release `v1.0.0`.

### Added

- Every LoRa chip of Semtech on an SPI: SX127x, SX126x, LLCC68, SX128x and LR11xx,
  chosen by one line in `lora_config.h`.
- A network: nodes with numbers, answers, tries, and a look at the air before a
  packet is sent.
- Relays, for nodes too far apart to hear each other.
- Encryption and proof of every message with AES-128, as an option.
- Three ranges by name, and `lora_set_modem()` for settings of your own.
- `lora_send_nb()` and `lora_process()`, for a main loop with other work.
- FreeRTOS and ThreadX, through osal.

### Changed

- The licence is Apache 2.0 now. It was GPL 3.0.

### Removed

- FSK. This library is for LoRa only.

### Fixed

- `lora_process()` tells how the last message of `lora_send_nb()` ended. A `lora_send()`
  in another thread could put its own result there, so a message nobody had answered was
  told as delivered.
