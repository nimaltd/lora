# 📡 lora

[![CI](https://github.com/nimaltd/lora/actions/workflows/ci.yml/badge.svg)](https://github.com/nimaltd/lora/actions/workflows/ci.yml)
[![Stars](https://img.shields.io/github/stars/nimaltd/lora?style=social)](https://github.com/nimaltd/lora)
[![License](https://img.shields.io/badge/license-Apache--2.0-blue)](LICENSE.md)

A library for LoRa radio modules, written in C for the STM32 HAL. One library for every LoRa chip, with a small network of its own.

You give each board a number, and send a message to a number. The library sees to it that the message arrives, and tells you if it did not. It works on any STM32 family, bare metal or with FreeRTOS or ThreadX.

---

## ✨ What you get

- Three calls for most programs: `lora_init()`, `lora_send()` and `lora_receive()`
- The same calls for every chip. One line in `lora_config.h` says which one is on your module
- `lora_send()` returns when the other node has the message, not when it left the antenna. Without an answer it sends again by itself
- A message arrives once, however often it was sent
- Before it sends, a node looks if the air is free, so many nodes can share one frequency
- Relays: a node in the middle repeats what the others say, for those too far apart. Nothing to set up but one call
- Encryption with AES-128, if you want it. Nobody can read a message, change one, or send an old one again
- Three ranges by name, near and quick to far and slow, so there is no need to know what a spreading factor is
- A chip that hangs or loses its supply is set up again without you
- No interrupt, no DMA and no timer. An SPI and three pins are all it takes
- Unit tested on every commit, with up to five nodes on a radio channel of the tests' own

### The chips

| `LORA_CHIP` | Chips | Modules, for example | Band |
|---|---|---|---|
| `LORA_CHIP_SX127X` | SX1272, SX1273, SX1276 to SX1279 | RFM95W, RFM98W, Ra-01, Ra-02 | 137 to 1020 MHz |
| `LORA_CHIP_SX126X` | SX1261, SX1262, SX1268 | Ra-01S, Ra-01SH, E22, Core1262 | 150 to 960 MHz |
| `LORA_CHIP_LLCC68` | LLCC68 | Ra-01SC, Ra-01SCH | 150 to 960 MHz |
| `LORA_CHIP_SX128X` | SX1280, SX1281 | E28 | 2.4 GHz |
| `LORA_CHIP_LR11XX` | LR1110, LR1120, LR1121 | E80 | 150 to 960 MHz, and 2.4 GHz with the last two |

Nodes with different chips hear each other, as long as they are on the same band. A module is made for one band only, whatever its chip can do.

A module with a UART in place of the SPI has a processor of its own, and does not work with this library. Those of Ebyte have a T in their name where these have an M: E22-400**T**22S and E22-400**M**22S.

It is not for LoRaWAN, and does not talk to its gateways.

---

## 📁 Layout

```
src/    lora.h, lora_config.h, lora_version.h
        lora.c        the calls, and what the radio does next
        lora_net.c    the network: answers, tries, relays
        lora_key.c    the encryption
        lora_bus.c    the SPI and the pins
        lora_priv.h   what these files share, not for you
        lora_sx127x.c, lora_sx126x.c, lora_sx128x.c, lora_lr11xx.c    the chips
test/   host unit tests, run on a PC
```

Installed into a project, the code keeps its `src/` folder, with the README, changelog and licence files around it. There is no `test/`: the section below about the tests refers to this repository, not to an installed copy.

All files are compiled, and those that your settings do not need come out empty.

`lora_version.h` is for code that needs to know the version: `#if LORA_VERSION >= LORA_VERSION_OF(2, 0, 0)`, or `LORA_VERSION_STRING` to print it.

---

## ⚙️ Installing it

[libNIMA](https://github.com/nimaltd/libNIMA) copies the library into your project, `lora_config.h` included, and adds it to your CMake, STM32CubeIDE, Keil, IAR or Makefile project for you. Your project file is backed up first.

Get it once per machine from [its releases page](https://github.com/nimaltd/libNIMA/releases/latest): the installer for Windows, macOS or Linux, which puts the `libnima` command on your PATH as well.

Then, from the root of your STM32 project:

```bash
libnima nimaltd/lora
```

lora waits through [osal](https://github.com/nimaltd/osal), so libNIMA puts that in first, and asks for its folder like any library. If it is in your project already, it is kept, and nothing is asked.

### From a downloaded zip

Downloaded this repository with **Code**, **Download ZIP**? Give libNIMA the zip in place of `nimaltd/lora`, with no need to unpack it:

```bash
libnima D:/Downloads/lora-main.zip
```

Only the files the library needs are copied into your project, and the zip is left alone. An unpacked folder works the same way. On a machine with no internet, give it osal's as well, so it does not try to fetch it: `libnima D:/Downloads/lora-main.zip D:/Downloads/osal-main.zip`. [libNIMA's README](https://github.com/nimaltd/libNIMA#using-it) has every option, and how to install on a machine with no internet at all.

### Updating, and pinning a version

Run the same command again. Every file is replaced, and your settings in `lora_config.h` are kept: whatever is between `USER CODE BEGIN LORA_CONFIGURATION` and `USER CODE END LORA_CONFIGURATION`. Anything you changed outside those lines is saved to a `.bak` file first. osal is updated only when lora needs a newer one, and your setting in `osal_config.h` is kept.

By default you get the newest code on `main`. To hold a project on one version, add `--ref` with a commit:

```bash
libnima nimaltd/lora --ref 6c62d73
```

### Or copy the files in by hand

1. Copy the four headers in `src` into your project's `Core/Inc`
2. Copy the eight `.c` files in `src` into your project's `Core/Src`
3. Copy every header in the `src` folder of [osal](https://github.com/nimaltd/osal) into `Core/Inc`

### Or add the whole repository to a CMake build

If you keep this repository as a submodule rather than installing it:

```cmake
add_subdirectory(osal)     # lora needs it, and links it for you
add_subdirectory(lora)
target_link_libraries(${CMAKE_PROJECT_NAME} nimaltd::lora)
```

`target_link_libraries` has no `PRIVATE` on purpose. CubeMX links your application without one, and CMake refuses to mix the two forms on one target. Your settings are in `lora/src/lora_config.h`, and the RTOS setting in `osal/src/osal_config.h`, beside `osal.h`.

The target is INTERFACE, the same kind `libnima` writes: the sources compile as part of your own target, so they find `main.h` and the HAL with your include paths and defines.

---

## 🔌 Wiring and CubeMX

| Module pin | Goes to |
|---|---|
| VCC, 3.3V | 3.3 V that can give 200 mA, with 10 uF close to the module. **Not 5 V** |
| GND | Ground, all of them |
| SCK, MOSI, MISO | The SPI |
| NSS, CS | Any free pin |
| RESET, NRST | Any free pin |
| BUSY | Any free pin. An SX127x has none |
| DIO0, DIO1 and so on | Nothing |
| ANT | **An antenna for its band, before you send.** Without one, the output can break |

In CubeMX:

1. **SPI**, Full-Duplex Master, Motorola, **8 Bits**, MSB First, **CPOL Low** and **CPHA 1 Edge**, NSS by software
2. The prescaler so that the baud rate is 10 MBits/s or less. With wires of 20 cm, start at 1
3. A **GPIO_Output** with the label `LORA_CS`, output level **High**
4. A **GPIO_Output** with the label `LORA_RESET`, output level **High**
5. A **GPIO_Input** with the label `LORA_BUSY`, unless you have an SX127x
6. On an H5, H7, U5 or another family that has it: **Master Keep Io State** at Enable, so that SCK does not float between two transfers

No interrupt, no DMA and no timer is needed. Other chips can share the SPI, each with a chip select pin of its own.

`lora_config.h` has the SPI and the pins. As shipped that is SPI1. For another one, write the name of its handle:

```c
#define LORA_SPI                hspi2
```

### Your module

The first settings in `lora_config.h` say what is on the module. These are the values for some of them:

| Module | `LORA_CHIP` | `LORA_PA` | `LORA_TCXO_MV` | And |
|---|---|---|---|---|
| RFM95W, RFM96W, RFM98W | `LORA_CHIP_SX127X` | `LORA_PA_HIGH` | 0 | |
| Ra-01, Ra-01H, Ra-02 | `LORA_CHIP_SX127X` | `LORA_PA_HIGH` | 0 | |
| Ra-01S, Ra-01SH | `LORA_CHIP_SX126X` | `LORA_PA_HIGH` | 0 | `LORA_DIO2_SWITCH 1` |
| Ra-01SC, Ra-01SCH | `LORA_CHIP_LLCC68` | `LORA_PA_HIGH` | 0 | `LORA_DIO2_SWITCH 1` |
| E22-400M22S, E22-900M22S | `LORA_CHIP_SX126X` | `LORA_PA_HIGH` | 1800 | `LORA_DIO2_SWITCH 1`, DIO2 wired to TXEN, and [RXEN](#an-antenna-switch-on-pins-of-the-stm32) to a pin |
| E80-900M2213S | `LORA_CHIP_LR11XX` | `LORA_PA_HIGH` | 1800 | `LORA_LR11XX_SWITCH 0x07U, 0x00U, 0x02U, 0x03U, 0x01U, 0x00U` |

For any other, its datasheet has the answers:

- **Crystal or TCXO?** A crystal means `LORA_TCXO_MV 0`. For a TCXO, look for the voltage that DIO3 gives it, most often 1.8 V or 3.3 V. With a wrong value `lora_init()` returns `LORA_ERR_CRYSTAL`
- **TXEN and RXEN**, or another pin that moves an antenna switch? See [below](#an-antenna-switch-on-pins-of-the-stm32)
- **SX1261**: `LORA_PA_LOW`. It has no other output

### An antenna switch on pins of the STM32

Some modules have one antenna for sending and receiving, and leave it to you to move the switch between them. Write this function anywhere in your code, and the library calls it at the right moments:

```c
void lora_antenna_cb(lora_antenna_t antenna)
{
    HAL_GPIO_WritePin(RXEN_GPIO_Port, RXEN_Pin,
                      (antenna == LORA_ANTENNA_RECEIVE) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
```

`antenna` is `LORA_ANTENNA_RECEIVE`, `LORA_ANTENNA_SEND` or `LORA_ANTENNA_OFF`. Do no more than this in it, and call nothing of the library.

A module that sends but hears nothing, or is heard only from one meter away, most often has a switch that nobody moves.

---

## 🚀 Getting started

Two boards. The first has the number 1, and says hello to number 2:

```c
#include "lora.h"

int main(void)
{
    lora_message_t message;

    /* ... HAL init, MX_GPIO_Init(), MX_SPI1_Init() ... */

    lora_init(1);

    while (1)
    {
        if (lora_send(2, "hello", 5) == LORA_ERR_NONE)
        {
            /* Number 2 has it. */
        }

        /* A second until the next one, in which this node hears the others. */
        lora_receive(&message, 1000);
    }
}
```

The second has the number 2, and listens:

```c
lora_init(2);

while (1)
{
    if (lora_receive(&message, 1000) == LORA_ERR_NONE)
    {
        printf("%u says %s, at %d dBm\r\n", message.from, message.data, message.rssi);
    }
}
```

That is all of it. Every call returns `LORA_ERR_NONE` when it worked, which is 0. So check for it by name: `if (lora_send(...))` would mean "if it failed".

What came in is in the message:

| Member | Is |
|---|---|
| `data`, `len` | What was sent. A 0 follows it, so text can be used as a string at once |
| `from`, `to` | The number of the node that sent it, and yours or `LORA_ALL` |
| `rssi` | How strong it was, in dBm. -40 is next to you, -120 is almost nothing |
| `snr` | How far it was above the noise, in dB. LoRa still works at -10 |
| `hops` | How many relays it came through |

A message is bytes, of any kind. A struct works as well:

```c
typedef struct
{
    int16_t  temperature;
    uint16_t humidity;

} weather_t;

weather_t weather = { .temperature = 215, .humidity = 48 };

lora_send(2, &weather, sizeof(weather));
```

### To all

`lora_send(LORA_ALL, "hello", 5)` reaches every node that hears it. Nobody answers that, so it returns `LORA_ERR_NONE` as soon as it is out, and you do not know who has it.

### One rule

The radio does nothing by itself. It hears, answers and repeats while one of these runs: `lora_receive()`, `lora_send()` or `lora_process()`. So let your program come by one of them often, and use `lora_receive(&message, 1000)` where you had `HAL_Delay(1000)`.

How often is `LORA_LOOP_MS` in `lora_config.h`, 20 ms as shipped. The other nodes wait that long for an answer. If your main loop takes 200 ms at its worst, write 200 there, and in all nodes. If a node is busy for longer now and then, nothing is lost: the other one tries again.

### Without waiting

For a main loop with other work. `lora_send_nb()` returns at once, and `lora_process()` says how it goes:

```c
while (1)
{
    lora_err_t err = lora_process();

    if ((err != LORA_ERR_BUSY) && button_was_pressed())
    {
        lora_send_nb(2, "on", 2);
    }

    if (lora_receive(&message, 0) == LORA_ERR_NONE)
    {
        /* A message. With 0 it only looks if there is one. */
    }

    /* The rest of your program. */
}
```

`lora_process()` returns `LORA_ERR_BUSY` while a message of `lora_send_nb()` is on its way. After that it returns how that one ended, until you begin the next one. A `lora_send()` in between changes nothing of that: it returns its own result. The data is copied, so it need not stay.

---

## 🛰️ Range

Slow is far. `LORA_RANGE` in `lora_config.h`, or `lora_set_range()` in the running program, chooses between three. **It has to be the same in all nodes.**

| `LORA_RANGE_` | 20 bytes are on the air | `lora_send()` takes, with the answer | An SX1276 hears down to |
|---|---|---|---|
| `FAST` | 67 ms | 0.13 s | -123 dBm |
| `NORMAL` | 227 ms | 0.4 s | -129 dBm |
| `FAR` | 1.6 s | 2.8 s | -136 dBm |

At 2.4 GHz the same three take 11, 130 and 1010 ms on the air.

Every 6 dB is twice as far in the open. What counts more than any setting is the antenna: high up, upright, in free sight of the other one, and made for the band. Walls and wet leaves cost more than kilometers.

An LLCC68 cannot do `FAR`.

### Settings of your own

`lora_set_modem()` takes the spreading factor, the bandwidth and the coding rate, for those who know what they want:

```c
lora_set_modem(9, 500000, 5);       /* SF9, 500 kHz, 4/5 */
```

`lora_set_frequency()` moves to another channel, and `lora_set_power()` changes the power, both at any time that nothing is being sent.

### What the law allows

The bands are free, but not without rules. For the ones used most:

| Where | Band | Power | Time on the air |
|---|---|---|---|
| Europe and many others | 433.05 to 434.79 MHz | 10 dBm | 10 % |
| Europe | 868.0 to 868.6 MHz | 14 dBm | 1 % |
| Europe | 869.4 to 869.65 MHz | 27 dBm | 10 % |
| USA, Canada | 902 to 928 MHz | 30 dBm | No limit, but a bandwidth of 500 kHz: `lora_set_modem(9, 500000, 5)` |

This is a help and no legal advice, so look up the rules of your country. The antenna counts too: one with a gain of 3 dBi adds 3 dB.

1 % of an hour is 36 s. That is some 150 messages of 20 bytes in `NORMAL`, and 21 in `FAR`. The library does not stop you. `lora_air_time_ms(20)` tells how long a message of 20 bytes takes, and `lora.data.air_ms` how long the node has been sending since `lora_init()`, with its answers and what it repeats for others.

---

## 🕸️ The network

- Every node has a number from 0 to 254, and no two have the same
- `LORA_NETWORK` is the number of your network. A neighbor with another one does not disturb you, apart from the air you share
- There is no master. Any node can send to any other at any time

### Relays

Two nodes too far apart can talk through one between them. In `lora_config.h` of all nodes:

```c
#define LORA_HOPS               1U
```

And in the node that is to repeat, after `lora_init()`:

```c
lora_set_relay(true);
```

Nothing else changes. That node still sends and receives messages of its own, and there may be several. The nodes find out by themselves how far a message has to go: to a neighbor it goes directly, and only what needs a relay goes through one.

`LORA_HOPS` is the most relays in a row, up to 7. It has a price: a message through a relay takes about 1.7 s in `NORMAL`, and to know that a node is not there takes longer, since the answer could still be on its way:

| `LORA_HOPS` | `LORA_ERR_NO_ANSWER` after, in `NORMAL` |
|---|---|
| 0, as shipped | 4 s |
| 1 | 19 s |
| 2 | 34 s |
| 3 | 49 s |

A relay has to be awake all the time, so it wants a supply and no battery.

### What `LORA_ERR_NO_ANSWER` means

The message was sent `LORA_TRIES` times, and no answer came. The other node is off, too far away, on another frequency, range or network, has another key, or did not call the library.

It does not prove that the message did not arrive: the answers can be lost as well. For something that must not be done twice, put a number of your own into the message, or send what is to be ("the pump is on") and not what to do ("switch the pump").

If the other node's inbox is full, because nobody calls `lora_receive()` there, it does not answer either.

---

## 🔑 Encryption

Without it, everyone with a module can read your messages, and send some of their own. In `lora_config.h` of all nodes:

```c
#define LORA_USE_KEY            1
```

And after `lora_init()`, 16 bytes that only you know, the same in all nodes:

```c
static const uint8_t key[LORA_KEY_SIZE] = {
    0x3A, 0x91, 0x5C, 0x07, 0xE2, 0x48, 0xB6, 0x1D, 0x7F, 0xC4, 0x20, 0x99, 0x5E, 0xD3, 0x0B, 0x86
};

lora_set_key(key);
```

Take bytes of your own, from a generator of random numbers and not from a word. Everything else stays as it is.

- Nobody without the key can read a message, change one, or make one that is accepted
- Nobody can record a message to a node and send it again later, to open your gate once more
- A message grows by 8 bytes, and the first one to a node after a restart takes two more packets
- A node with another key is a node that does not answer: `LORA_ERR_NO_ANSWER`

A message to `LORA_ALL` is encrypted too, but it can be recorded and played again, since there is no one node to agree with. Do not open a gate with it. The numbers of the nodes and the length of a message can be seen by all.

The key is in the flash of every node. Who has a board in his hands can read it out, unless you turn on the read protection of the STM32.

---

## 📻 Without the network

To talk to a device that does not use this library, turn the network off:

```c
#define LORA_USE_NETWORK        0
```

Your bytes then go out as they are, up to 255, and every packet on the air comes in. There are no numbers, no answers and no relays, `from`, `to` and `hops` are 0, and the first argument of `lora_send()` does nothing. Both sides must have the same frequency, spreading factor, bandwidth, coding rate and sync word. The sync word is 0x12, which is what most libraries use, and `lora_set_sync_word()` changes it.

As an example, the defaults of Sandeep Mistry's library for Arduino are `lora_set_modem(7, 125000, 5)`.

---

## 🎛️ Settings

All of them are in `lora_config.h`, and the compiler stops at one that does not fit.

| Setting | What it does | Same in all nodes |
|---|---|---|
| `LORA_CHIP`, `LORA_PA`, `LORA_TCXO_MV`, `LORA_DCDC`, `LORA_DIO2_SWITCH`, `LORA_LR11XX_SWITCH` | [Your module](#your-module) | |
| `LORA_CS_PORT`, `LORA_CS_PIN`, `LORA_RESET_PORT`, `LORA_RESET_PIN`, `LORA_BUSY_PORT`, `LORA_BUSY_PIN` | Its pins. They fit the labels above | |
| `LORA_FREQUENCY` | In Hz | Yes |
| `LORA_POWER` | In dBm | |
| `LORA_RANGE` | [Near or far](#%EF%B8%8F-range) | Yes |
| `LORA_USE_NETWORK` | `0` for [your bytes as they are](#-without-the-network) | Yes |
| `LORA_NETWORK` | The number of your network | Yes |
| `LORA_TRIES` | How often a message is sent until an answer comes | |
| `LORA_HOPS` | The most [relays](#relays) between two nodes | Yes |
| `LORA_LOOP_MS` | The longest time your program does not [come by](#one-rule) | Yes, the longest of all |
| `LORA_USE_KEY` | [Encryption](#-encryption) | Yes |
| `LORA_DATA_MAX` | The most bytes in a message | Yes |
| `LORA_INBOX` | Messages that wait for `lora_receive()` | |
| `LORA_OUTBOX` | Answers and relayed messages that wait for free air | |
| `LORA_PEERS` | Nodes that are remembered. With more, the first message to one takes longer | |

### What it takes

On a Cortex-M4 with `-Os`, depending on the chip:

| | Flash | RAM |
|---|---|---|
| As shipped | 5.6 to 6.0 KB | 1.0 KB |
| With `LORA_USE_KEY 1` | 7.5 to 7.9 KB | 1.2 KB |
| With `LORA_USE_NETWORK 0` | 4.2 to 4.6 KB | 0.5 KB |

Most of the RAM is `LORA_INBOX` and `LORA_OUTBOX` times a message of `LORA_DATA_MAX` bytes, 64 as shipped. Nothing is taken from the heap.

---

## 🔋 On a battery

`lora_sleep()` turns the radio off, to about a microampere. The next `lora_send()` or `lora_receive()` turns it on again:

```c
lora_send(1, &weather, sizeof(weather));
lora_sleep();

/* Stop mode, and the RTC wakes the STM32 in ten minutes. */
```

A node that sleeps hears nothing, so the others cannot reach it. Let it ask for news itself: it sends, then waits a second in `lora_receive()`, then sleeps.

Listening takes 5 to 15 mA, sending 30 to 140 mA.

`lora_sleep()` returns `LORA_ERR_BUSY` while a message, or an answer to one that just came, is on its way.

---

## 🧵 With an RTOS

Set `OSAL_RTOS` in your `osal_config.h`:

| Value | For |
|---|---|
| `OSAL_RTOS_NONE` | Bare metal, no RTOS |
| `OSAL_RTOS_CMSIS_V1` | FreeRTOS through CMSIS-RTOS v1, `cmsis_os.h` |
| `OSAL_RTOS_CMSIS_V2` | FreeRTOS through CMSIS-RTOS v2, `cmsis_os2.h` |
| `OSAL_RTOS_THREADX` | ThreadX, `tx_api.h` |

Give the radio a thread that waits for messages, and send from any other:

```c
void radio_thread(void *argument)
{
    lora_message_t message;

    lora_init(1);

    for (;;)
    {
        if (lora_receive(&message, HAL_MAX_DELAY) == LORA_ERR_NONE)
        {
            /* ... */
        }
    }
}
```

All calls may come from several threads at once, after `lora_init()` has returned. `lora_send()` from two threads: the second one waits for its turn. Keep `lora_send_nb()` to one thread, as `lora_process()` tells how its last message went, and there is only one last message. The calls that wait sleep a tick at a time, and your other threads run.

Start the RTOS first. With one set, call every function from a thread, `lora_init()` included, and never from `main()` before the kernel starts. Other chips on the same SPI need a mutex of yours around them and around the library's calls, or an SPI of their own, which is simpler.

---

## 🧰 API

| Function | What it does |
|---|---|
| `lora_err_t lora_init(uint8_t node)` | Set up the radio, and listen |
| `lora_err_t lora_send(uint8_t to, const void *data, uint8_t len)` | Send a message, and wait until the other node has it |
| `lora_err_t lora_receive(lora_message_t *message, uint32_t timeout_ms)` | Take the next message, and wait for one that long. 0 only looks, `HAL_MAX_DELAY` waits for ever |
| `lora_err_t lora_send_nb(uint8_t to, const void *data, uint8_t len)` | Begin to send, and return at once |
| `lora_err_t lora_process(void)` | Let the radio work, and say how the message of `lora_send_nb()` goes |
| `lora_err_t lora_sleep(void)` | Turn the radio off until the next call |
| `lora_err_t lora_set_frequency(uint32_t hz)` | Another frequency |
| `lora_err_t lora_set_power(int8_t dbm)` | Another power |
| `lora_err_t lora_set_range(uint8_t range)` | `LORA_RANGE_FAST`, `LORA_RANGE_NORMAL` or `LORA_RANGE_FAR` |
| `lora_err_t lora_set_modem(uint8_t spreading, uint32_t bandwidth, uint8_t coding)` | Settings of your own: 7 to 12, in Hz, and 5 to 8 for 4/5 to 4/8 |
| `lora_err_t lora_set_sync_word(uint8_t sync_word)` | Another sync word than 0x12 |
| `lora_err_t lora_set_key(const uint8_t key[16])` | The key, with `LORA_USE_KEY` |
| `lora_err_t lora_set_relay(bool on)` | Repeat for others, or stop that |
| `uint32_t lora_air_time_ms(uint8_t len)` | How long a message of that many bytes is on the air |
| `void lora_antenna_cb(lora_antenna_t antenna)` | Yours to write, for [an antenna switch](#an-antenna-switch-on-pins-of-the-stm32) |

| Error | Means |
|---|---|
| `LORA_ERR_NONE` | Done. From `lora_send()`: the other node has it |
| `LORA_ERR_INVALID` | No `lora_init()`, an SPI set up wrong, or a value out of its range |
| `LORA_ERR_BUSY` | A message is on its way |
| `LORA_ERR_TIMEOUT` | No message came in that time. From `lora_send()`: somebody else sent without end, and the air never got free |
| `LORA_ERR_NO_ANSWER` | [Nobody answered](#what-lora_err_no_answer-means) |
| `LORA_ERR_KEY` | `LORA_USE_KEY` is 1, and `lora_set_key()` was not called |
| `LORA_ERR_SPI` | The HAL refused a transfer, or timed it out |
| `LORA_ERR_NO_DEVICE` | The chip does not answer, or is another one than `LORA_CHIP` |
| `LORA_ERR_CRYSTAL` | The chip has no clock: `LORA_TCXO_MV` does not fit the module |
| `LORA_ERR_DEVICE` | The chip did not do what it was told |
| `LORA_ERR_UNSUPPORTED` | This chip cannot do that, or `lora_set_relay()` with `LORA_HOPS 0` |
| `LORA_ERR_MUTEX` | The RTOS could not create or take the mutex |

`lora.data` is for you to read at any time: `air_ms`, and `rssi` and `snr` of the last packet for this node, the answers too. So after `lora_send()` they tell how well you hear the other one.

None of the functions may be called from an interrupt.

A `NULL` pointer is a bug in the calling code, so it is not returned as an error: `assert_param()` stops at it, the way the HAL does. That needs **Enable Full Assert** in CubeMX (Project Manager, Code Generator), which defines `USE_FULL_ASSERT`. Turn it on while developing, and a `NULL` lands in `assert_failed()` with the file and line. Without it, nothing checks.

What is not in it: LoRaWAN, the STM32WL with its radio inside, FSK and the other ways these chips can send, waking up a sleeping node over the air, spreading factors 5 and 6, bandwidths under 62.5 kHz, and two radios on one STM32.

---

## 🧪 Running the tests

The tests run on your PC, not on hardware. The HAL and osal are replaced by fakes, and there are five nodes, each with a chip of its own that has the commands, registers and buffers of its datasheet. They share a radio channel where a packet takes the time it takes, two at once destroy each other, and a node hears only those near enough. There, messages are lost, answers are lost, nodes lose their supply in the middle, chips hang, and someone records packets and plays them again. Each test runs for every chip, with and without a key and a network. You need cmake and any C compiler, nothing else: [Unity](https://github.com/ThrowTheSwitch/Unity) is vendored into `test/unity/`, so there is nothing to install.

One command does everything:

```bash
python test/run_tests.py
```

It configures, builds and runs the suites, then tells you plainly whether they passed. The RTOS is osal's, with its own tests. Add `--clean` to start from an empty build folder.

If you prefer doing it by hand:

```bash
cmake -S test -B test/build
cmake --build test/build
ctest --test-dir test/build --output-on-failure
```

---

## 🛠️ Troubleshooting

**`LORA_ERR_INVALID` from `lora_init()`.** Look at the SPI in CubeMX: **8 Bits**, **CPOL Low** and **CPHA 1 Edge**. On many families CubeMX begins with 4 bits. The number of a node is 254 at most.

**`LORA_ERR_NO_DEVICE`.** MISO and MOSI the wrong way round, no RESET, another pin than the one in `lora_config.h`, or another chip than `LORA_CHIP`. An Ra-01 and an Ra-01S look the same and have different chips.

**`LORA_ERR_CRYSTAL`.** `LORA_TCXO_MV` is not what the module needs. Try 0, then 1800 and 3300.

**`LORA_ERR_NO_ANSWER`, always.** Put the boards on one table, and compare `lora_config.h` of both: every line with a "Yes" in [the table](#%EF%B8%8F-settings) has to be the same. Is the other one in `lora_receive()`, or in a `HAL_Delay()`? Have both an antenna? Does the module have a TXEN or RXEN pin? On one table with full power two modules can also be too loud for each other: a few meters between them, or `lora_set_power(2)`.

**It works on the table and not in the next house.** Look at `message.rssi`. It should be about -30 on the table, and fall slowly as you go away. If it is -90 on the table, the antenna is not connected, is for another band, or its switch is not moved.

**The STM32 restarts when it sends.** The supply is too weak. The module takes up to 140 mA, and the small regulators on some boards do not have that to give.

**Now and then a message takes much longer.** It was lost and sent again, which is what the tries are for. If it is often, two nodes send at the same moment: do not let all of them send on the full minute.

**Two of my networks disturb each other.** They share the air. Give them frequencies 200 kHz or more apart, 500 kHz at 2.4 GHz and more.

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
