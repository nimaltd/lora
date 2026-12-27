/**
 * @file        lora_config.h
 * @brief       Settings of lora.
 *
 * @author      Nima Askari (NimaLTD)
 * @website     https://nimaltd.com
 * @email       nima.askari@gmail.com
 * @github      https://www.github.com/nimaltd
 * @linkedin    https://www.linkedin.com/in/nimaltd
 * @youtube     https://www.youtube.com/@nimaltd
 * @instagram   https://instagram.com/github.nimaltd
 *
 * @copyright   (c) 2026 Nima Askari (NimaLTD)
 *              SPDX-License-Identifier: Apache-2.0
 *              See LICENSE.md in the project root for the full license text.
 *
 * @note        Your settings go between the USER CODE markers. The installer
 *              replaces the rest of this file on every update and keeps what
 *              is between them, so a setting you changed is never lost.
 */

#ifndef LORA_CONFIG_H
#define LORA_CONFIG_H

/*
 * ****************************************************************************************************
 * Configuration
 * ****************************************************************************************************
*/

/* USER CODE BEGIN LORA_CONFIGURATION */

/* ---- The chip ---------------------------------------------------------------------------------- */

/* The chip on your module. Only the code for that one is compiled:

       LORA_CHIP_SX127X    SX1272, SX1273, SX1276 to SX1279: RFM95, RFM98, Ra-01, Ra-02
       LORA_CHIP_SX126X    SX1261, SX1262, SX1268: Ra-01S, Ra-01SH, E22, Core1262
       LORA_CHIP_LLCC68    LLCC68: Ra-01SC, E220
       LORA_CHIP_SX128X    SX1280, SX1281, for 2.4 GHz: E28
       LORA_CHIP_LR11XX    LR1110, LR1120, LR1121: E80 */
#define LORA_CHIP               LORA_CHIP_SX127X

/* The SPI it is on, by the name of its handle in CubeMX: hspi1 is SPI1. */
#define LORA_SPI                hspi1

/* Its pins, by the User Label they have in CubeMX. SX127x: no BUSY, and RESET may be left out. */
#define LORA_CS_PORT            LORA_CS_GPIO_Port
#define LORA_CS_PIN             LORA_CS_Pin
#define LORA_RESET_PORT         LORA_RESET_GPIO_Port
#define LORA_RESET_PIN          LORA_RESET_Pin
#define LORA_BUSY_PORT          LORA_BUSY_GPIO_Port
#define LORA_BUSY_PIN           LORA_BUSY_Pin

/* Which of the chip's two outputs has the antenna, as the module's datasheet says:

       LORA_PA_HIGH        SX127x PA_BOOST, SX1262, SX1268, LLCC68, and LR11xx high power
       LORA_PA_LOW         SX127x RFO, SX1261, and LR11xx low power */
#define LORA_PA                 LORA_PA_HIGH

/* The TCXO of the module in millivolts, or 0 if it has a plain crystal. One of 1600, 1700, 1800,
   2200, 2400, 2700, 3000 and 3300. */
#define LORA_TCXO_MV            0

/* 1: the module has the coil for the chip's DC-DC converter, as nearly all have. 0: it has not.
   Not for SX127x. */
#define LORA_DCDC               1

/* 1: DIO2 of the chip moves the antenna switch, as on most modules. SX126x and LLCC68 only. */
#define LORA_DIO2_SWITCH        1

/* LR11xx only. The pins DIO5 to DIO10 that move the antenna switch, as bits 0 to 5: the pins that
   are used, and those that are high in standby, receiving, sending low power, sending high power
   and sending at 2.4 GHz. These are the values of Semtech's own board. */
#define LORA_LR11XX_SWITCH      0x0FU, 0x00U, 0x01U, 0x03U, 0x02U, 0x00U

/* ---- The air: the same in all nodes, but for the power ------------------------------------------ */

/* In Hz. Your module is made for one band, and your country allows some of them only. */
#define LORA_FREQUENCY          434000000U

/* In dBm. What the law allows is often less than the chip can do.

       SX127x              2 to 20 (LORA_PA_LOW: 0 to 14)
       SX128x, 2.4 GHz     -18 to 13
       all others          -9 to 22 (LORA_PA_LOW: -17 to 14) */
#define LORA_POWER              10

/* Near and quick, or far and slow. A message of 20 bytes is on the air for about:

       LORA_RANGE_FAST     70 ms
       LORA_RANGE_NORMAL   230 ms
       LORA_RANGE_FAR      1650 ms, not with an LLCC68

   At 2.4 GHz 11, 130 and 1010 ms. */
#define LORA_RANGE              LORA_RANGE_NORMAL

/* ---- The network -------------------------------------------------------------------------------- */

/* 1: nodes with numbers, answers, repeats and relays. 0: your bytes go out as they are, and all
   packets on the air come in, to talk to devices that do not use this library. */
#define LORA_USE_NETWORK        1

/* The number of your network, 0 to 255. Others near you with another number are not heard. */
#define LORA_NETWORK            1U

/* How often a message is sent until its answer comes, 1 to 15. */
#define LORA_TRIES              4U

/* The most relays between two nodes, 0 to 7, see lora_set_relay(). With each one it takes longer to
   know that a node is not there: with LORA_RANGE_NORMAL 4 seconds, 19 with one relay, 34 with two. */
#define LORA_HOPS               0U

/* The longest time, in milliseconds, that a node of the network does not call the library. The
   others wait that long for its answer. */
#define LORA_LOOP_MS            20U

/* 1: all messages are encrypted and proven with a key, see lora_set_key(). */
#define LORA_USE_KEY            0

/* ---- The memory --------------------------------------------------------------------------------- */

/* The most bytes in one message: 248 at most, 240 with a key, 255 without the network. */
#define LORA_DATA_MAX           64U

/* Messages that wait for lora_receive(), 1 to 255. */
#define LORA_INBOX              4U

/* Answers and relayed messages that wait for their turn on the air, 1 to 32. */
#define LORA_OUTBOX             4U

/* Nodes whose way is remembered, 1 to 254. There can be more, the first message to one that is
   not remembered only takes longer. */
#define LORA_PEERS              8U

/* USER CODE END LORA_CONFIGURATION */

#endif /* LORA_CONFIG_H */
