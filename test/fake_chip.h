/**
 * @file        fake_chip.h
 * @brief       A LoRa chip as the library sees it: the bytes on its SPI and its pins.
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
 * @note        Each family has its own file, which turns the bytes into the settings
 *              of a radio. What the chip would not take, or would take and do wrong,
 *              fails the test at once.
 */

#ifndef FAKE_CHIP_H
#define FAKE_CHIP_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <stdbool.h>
#include <stdint.h>

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* What happened to a chip. */
#define CHIP_SENT               0x01U
#define CHIP_RECEIVED           0x02U
#define CHIP_BROKEN             0x04U
#define CHIP_HEADER             0x08U
#define CHIP_CHECKED            0x10U
#define CHIP_PREAMBLE           0x40U   /* A preamble began.                            */
#define CHIP_TAKEN              0x20U

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief What a chip does.
 */
typedef enum
{
    CHIP_SLEEP   = 0, /**< Nothing, and it forgot all but for an SX127x. */
    CHIP_STANDBY = 1, /**< It waits for a command.                       */
    CHIP_RECEIVE = 2, /**< It listens.                                   */
    CHIP_SEND    = 3, /**< It sends.                                     */
    CHIP_CHECK   = 4, /**< It looks whether somebody else does.          */

} chip_mode_t;

/*****************************************************************************************************/
/**
 * @brief How the pins of a chip are that has no supply any more.
 */
typedef enum
{
    CHIP_ALIVE     = 0, /**< It has one.                 */
    CHIP_DEAD      = 1, /**< BUSY and MISO are high.     */
    CHIP_DEAD_HIGH = 2, /**< BUSY is low, MISO is high.  */
    CHIP_DEAD_LOW  = 3, /**< Both are low.               */

} chip_death_t;

/*****************************************************************************************************/
/**
 * @brief How a radio is set. Two that differ in any of the first ones do not hear each other.
 */
typedef struct
{
    uint32_t hz;        /**< The frequency.                                  */
    uint32_t bandwidth; /**< In Hz.                                          */
    uint8_t  spreading; /**< The spreading factor.                           */
    bool     slow;      /**< The low data rate mode.                         */
    uint8_t  sync_word; /**< As an SX127x has it.                            */
    bool     inverted;  /**< The IQ.                                         */
    bool     header;    /**< Each packet says how long it is.                */
    uint8_t  coding;    /**< 5 to 8.                                         */
    bool     crc;       /**< Each packet has one.                            */
    uint16_t preamble;  /**< Symbols.                                        */
    int8_t   dbm;       /**< The power.                                      */
    bool     high;      /**< It comes out of the high power output.          */

} chip_radio_t;

/*****************************************************************************************************/
/**
 * @brief A chip.
 */
typedef struct
{
    uint8_t      node;         /**< Whose it is.                                           */
    chip_mode_t  mode;         /**< What it does.                                          */
    uint64_t     since;        /**< Since when, in us.                                     */
    uint64_t     until;        /**< Until when, for sending and checking.                  */
    chip_radio_t radio;        /**< How it is set.                                         */
    uint8_t      events;       /**< CHIP_ bits that were not cleared yet.                  */
    int32_t      locked;       /**< The packet that comes in, or -1.                       */
    uint8_t      rx_len;       /**< The last packet: its bytes,                            */
    uint8_t      rx_at;        /**< where it begins in the buffer,                         */
    int16_t      rx_rssi;      /**< how strong it was,                                     */
    int8_t       rx_snr;       /**< and how far above the noise.                           */
    uint8_t      rx_next;      /**< Where the next one goes.                               */
    uint32_t     preamble;     /**< The packet it hears the start of, and 1. 0: none.      */
    uint8_t      buffer[256];  /**< The buffer.                                            */
    uint8_t      reg[0x1000];  /**< The registers.                                         */
    uint8_t      spi_in[300];  /**< What came over the SPI since it was selected.          */
    uint32_t     spi_count;    /**< How much.                                              */
    uint8_t      answer[300];  /**< The answer to it, or to the command before.            */
    uint32_t     answer_len;   /**< Its bytes.                                             */
    bool         selected;     /**< CS is low.                                             */
    bool         reset;        /**< RESET is low.                                          */
    bool         spoiled;      /**< The HAL broke the transfer off.                        */
    uint64_t     busy;         /**< Until when BUSY is high.                               */
    uint8_t      errors;       /**< 0x20: the crystal did not start.                       */
    uint32_t     tcxo_mv;      /**< The supply it gives a TCXO.                            */
    uint32_t     tcxo_us;      /**< And the time.                                          */
    bool         calibrated;   /**< All of it, with a clock that runs.                     */
    bool         dcdc;         /**< It uses its DC-DC converter.                           */
    bool         lora;         /**< It was told to do LoRa, not FSK.                       */
    bool         image;        /**< Its image is calibrated for the band.                  */
    bool         modem;        /**< The modem was set.                                     */
    bool         dio2_switch;  /**< DIO2 moves the antenna.                                */
    uint8_t      irq_pin;      /**< CHIP_ bits that raise the first interrupt pin.         */
    uint8_t      switches[8];  /**< LR11xx: what moves the antenna.                        */
    uint32_t     commands;     /**< Commands since the test began.                         */
    uint32_t     resets;       /**< And resets.                                            */
    uint32_t     checks;       /**< And how often it looked whether the air is free.       */

    /* What a test makes of it. */
    uint32_t     needs_mv;     /**< Its TCXO has that supply. 0: it has a plain crystal.   */
    uint8_t      version;      /**< What it says it is.                                    */
    chip_death_t dead;         /**< It does not answer any more.                           */
    bool         deaf;         /**< It sends and checks for ever.                          */
    bool         noisy;        /**< It takes noise for somebody who sends.                 */
    bool         hears;        /**< SX127x: it takes noise for a preamble.                 */
    uint32_t     spi_good;     /**< Transfers that work before those that do not.          */
    uint32_t     spi_bad;      /**< Transfers that do not work.                            */

} chip_t;

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief The supply of the chip comes on.
 */
void chip_power_on(chip_t *chip);

/*****************************************************************************************************/
/**
 * @brief The same for what only this family has. In its file.
 */
void chip_family_power_on(chip_t *chip);

/*****************************************************************************************************/
/**
 * @brief CS goes low or high.
 */
void chip_select(chip_t *chip, bool selected);

/*****************************************************************************************************/
/**
 * @brief One byte in, and one out. In the file of the family.
 */
uint8_t chip_byte(chip_t *chip, uint8_t in);

/*****************************************************************************************************/
/**
 * @brief CS went high: do what spi_in says. In the file of the family.
 */
void chip_command(chip_t *chip);

/*****************************************************************************************************/
/**
 * @brief Change what the chip does.
 */
void chip_mode(chip_t *chip, chip_mode_t mode);

/*****************************************************************************************************/
/**
 * @brief It begins to look whether somebody sends, for that many symbols.
 */
void chip_check(chip_t *chip, uint8_t symbols);

/*****************************************************************************************************/
/**
 * @brief It begins to send its buffer from there.
 */
void chip_send(chip_t *chip, uint8_t at, uint8_t len);

/*****************************************************************************************************/
/**
 * @brief A random number of its noise.
 */
uint8_t chip_noise(void);

/*****************************************************************************************************/
/**
 * @brief Fail the test, with what the library did wrong.
 */
void chip_wrong(const char *what, uint32_t value);

#endif /* FAKE_CHIP_H */
