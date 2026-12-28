/**
 * @file        lora.h
 * @brief       LoRa radio for every chip, with a small network of its own, on the STM32 HAL.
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
 */

#ifndef LORA_H
#define LORA_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <stdbool.h>
#include <stdint.h>

#include "lora_config.h"
#include "lora_version.h"
#include "main.h"
#include "osal.h"

/* The chips. */
#define LORA_CHIP_SX127X        1
#define LORA_CHIP_SX126X        2
#define LORA_CHIP_LLCC68        3
#define LORA_CHIP_SX128X        4
#define LORA_CHIP_LR11XX        5

/* The two outputs of a chip. */
#define LORA_PA_HIGH            1
#define LORA_PA_LOW             2

/* The ranges, for LORA_RANGE and lora_set_range(). */
#define LORA_RANGE_FAST         1
#define LORA_RANGE_NORMAL       2
#define LORA_RANGE_FAR          3

/*
 * ****************************************************************************************************
 * Configuration checks
 * ****************************************************************************************************
*/

#ifndef LORA_CHIP
#error "LORA_CHIP is not defined. Add it to lora_config.h"
#elif (LORA_CHIP < LORA_CHIP_SX127X) || (LORA_CHIP > LORA_CHIP_LR11XX)
#error "LORA_CHIP must be one of the LORA_CHIP_ values listed in lora_config.h"
#endif

#ifndef LORA_PA
#error "LORA_PA is not defined. Add it to lora_config.h"
#elif (LORA_PA != LORA_PA_HIGH) && (LORA_PA != LORA_PA_LOW)
#error "LORA_PA must be LORA_PA_HIGH or LORA_PA_LOW"
#endif

/* What the chip can do, both for the settings here and for what is set later. */
#if (LORA_CHIP == LORA_CHIP_SX127X)
#define LORA_FREQUENCY_OK(hz)   (((hz) >= 137000000U) && ((hz) <= 1020000000U))
#elif (LORA_CHIP == LORA_CHIP_SX128X)
#define LORA_FREQUENCY_OK(hz)   (((hz) >= 2400000000U) && ((hz) <= 2500000000U))
#elif (LORA_CHIP == LORA_CHIP_LR11XX)
#define LORA_FREQUENCY_OK(hz)   ((((hz) >= 150000000U) && ((hz) <= 960000000U)) || \
                                 (((hz) >= 2400000000U) && ((hz) <= 2500000000U)))
#else
#define LORA_FREQUENCY_OK(hz)   (((hz) >= 150000000U) && ((hz) <= 960000000U))
#endif

#if (LORA_CHIP == LORA_CHIP_SX127X) && (LORA_PA == LORA_PA_HIGH)
#define LORA_POWER_OK(hz, dbm)  (((dbm) >= 2) && ((dbm) <= 20))
#elif (LORA_CHIP == LORA_CHIP_SX127X)
#define LORA_POWER_OK(hz, dbm)  (((dbm) >= 0) && ((dbm) <= 14))
#elif (LORA_PA == LORA_PA_HIGH)
#define LORA_POWER_OK(hz, dbm)  (((hz) < 1000000000U) ? (((dbm) >= -9) && ((dbm) <= 22)) \
                                                      : (((dbm) >= -18) && ((dbm) <= 13)))
#else
#define LORA_POWER_OK(hz, dbm)  (((hz) < 1000000000U) ? (((dbm) >= -17) && ((dbm) <= 14)) \
                                                      : (((dbm) >= -18) && ((dbm) <= 13)))
#endif

#ifndef LORA_FREQUENCY
#error "LORA_FREQUENCY is not defined. Add it to lora_config.h"
#elif !LORA_FREQUENCY_OK(LORA_FREQUENCY)
#error "LORA_FREQUENCY is not one this chip can do"
#endif

#ifndef LORA_POWER
#error "LORA_POWER is not defined. Add it to lora_config.h"
#elif !LORA_POWER_OK(LORA_FREQUENCY, LORA_POWER)
#error "LORA_POWER is more or less than this output of the chip can do"
#endif

#ifndef LORA_RANGE
#error "LORA_RANGE is not defined. Add it to lora_config.h"
#elif (LORA_RANGE < LORA_RANGE_FAST) || (LORA_RANGE > LORA_RANGE_FAR)
#error "LORA_RANGE must be one of the LORA_RANGE_ values listed in lora_config.h"
#elif (LORA_RANGE == LORA_RANGE_FAR) && (LORA_CHIP == LORA_CHIP_LLCC68)
#error "An LLCC68 cannot do LORA_RANGE_FAR"
#endif

#ifndef LORA_SPI
#error "LORA_SPI is not defined. Add it to lora_config.h"
#endif

#if !defined(LORA_CS_PORT) || !defined(LORA_CS_PIN)
#error "LORA_CS_PORT or LORA_CS_PIN is not defined. Add it to lora_config.h"
#endif

#if (LORA_CHIP != LORA_CHIP_SX127X)
#if !defined(LORA_RESET_PORT) || !defined(LORA_RESET_PIN)
#error "LORA_RESET_PORT or LORA_RESET_PIN is not defined. Add it to lora_config.h"
#endif
#if !defined(LORA_BUSY_PORT) || !defined(LORA_BUSY_PIN)
#error "LORA_BUSY_PORT or LORA_BUSY_PIN is not defined. Add it to lora_config.h"
#endif
#endif

#ifndef LORA_TCXO_MV
#error "LORA_TCXO_MV is not defined. Add it to lora_config.h"
#elif (LORA_TCXO_MV != 0) && (LORA_TCXO_MV != 1600) && (LORA_TCXO_MV != 1700) && \
      (LORA_TCXO_MV != 1800) && (LORA_TCXO_MV != 2200) && (LORA_TCXO_MV != 2400) && \
      (LORA_TCXO_MV != 2700) && (LORA_TCXO_MV != 3000) && (LORA_TCXO_MV != 3300)
#error "LORA_TCXO_MV must be 0 or one of the voltages listed in lora_config.h"
#endif

#ifndef LORA_DCDC
#error "LORA_DCDC is not defined. Add it to lora_config.h"
#elif (LORA_DCDC != 0) && (LORA_DCDC != 1)
#error "LORA_DCDC must be 0 or 1"
#endif

#ifndef LORA_DIO2_SWITCH
#error "LORA_DIO2_SWITCH is not defined. Add it to lora_config.h"
#elif (LORA_DIO2_SWITCH != 0) && (LORA_DIO2_SWITCH != 1)
#error "LORA_DIO2_SWITCH must be 0 or 1"
#endif

#if (LORA_CHIP == LORA_CHIP_LR11XX) && !defined(LORA_LR11XX_SWITCH)
#error "LORA_LR11XX_SWITCH is not defined. Add it to lora_config.h"
#endif

#ifndef LORA_USE_NETWORK
#error "LORA_USE_NETWORK is not defined. Add it to lora_config.h"
#elif (LORA_USE_NETWORK != 0) && (LORA_USE_NETWORK != 1)
#error "LORA_USE_NETWORK must be 0 or 1"
#endif

#ifndef LORA_NETWORK
#error "LORA_NETWORK is not defined. Add it to lora_config.h"
#elif LORA_NETWORK > 255U
#error "LORA_NETWORK must be 0 to 255"
#endif

#ifndef LORA_TRIES
#error "LORA_TRIES is not defined. Add it to lora_config.h"
#elif (LORA_TRIES < 1U) || (LORA_TRIES > 15U)
#error "LORA_TRIES must be 1 to 15"
#endif

#ifndef LORA_HOPS
#error "LORA_HOPS is not defined. Add it to lora_config.h"
#elif LORA_HOPS > 7U
#error "LORA_HOPS must be 0 to 7"
#endif

#ifndef LORA_LOOP_MS
#error "LORA_LOOP_MS is not defined. Add it to lora_config.h"
#elif (LORA_LOOP_MS < 1U) || (LORA_LOOP_MS > 60000U)
#error "LORA_LOOP_MS must be 1 to 60000"
#endif

#ifndef LORA_USE_KEY
#error "LORA_USE_KEY is not defined. Add it to lora_config.h"
#elif (LORA_USE_KEY != 0) && (LORA_USE_KEY != 1)
#error "LORA_USE_KEY must be 0 or 1"
#elif (LORA_USE_KEY == 1) && (LORA_USE_NETWORK == 0)
#error "LORA_USE_KEY needs LORA_USE_NETWORK"
#endif

/* What the library adds to a message, in bytes. */
#if (LORA_USE_NETWORK == 0)
#define LORA_HEADER_SIZE        0U
#else
#define LORA_HEADER_SIZE        7U
#endif
#if (LORA_USE_KEY == 0)
#define LORA_TAG_SIZE           0U
#else
#define LORA_TAG_SIZE           8U
#endif

#ifndef LORA_DATA_MAX
#error "LORA_DATA_MAX is not defined. Add it to lora_config.h"
#elif (LORA_DATA_MAX < 4U) || ((LORA_HEADER_SIZE + LORA_DATA_MAX + LORA_TAG_SIZE) > 255U)
#error "LORA_DATA_MAX must be 4 to 248, or 240 with a key, or 255 without the network"
#endif

#ifndef LORA_INBOX
#error "LORA_INBOX is not defined. Add it to lora_config.h"
#elif (LORA_INBOX < 1U) || (LORA_INBOX > 255U)
#error "LORA_INBOX must be 1 to 255"
#endif

#ifndef LORA_OUTBOX
#error "LORA_OUTBOX is not defined. Add it to lora_config.h"
#elif (LORA_OUTBOX < 1U) || (LORA_OUTBOX > 32U)
#error "LORA_OUTBOX must be 1 to 32"
#endif

#ifndef LORA_PEERS
#error "LORA_PEERS is not defined. Add it to lora_config.h"
#elif (LORA_PEERS < 1U) || (LORA_PEERS > 254U)
#error "LORA_PEERS must be 1 to 254"
#endif

#ifdef __cplusplus
extern "C"
{
#endif

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define LORA_ALL                255U /**< To every node that hears it. Nobody answers.          */
#define LORA_KEY_SIZE           16U  /**< Bytes in a key.                                       */

/** The longest packet, as it goes over the air. */
#define LORA_FRAME_MAX          (LORA_HEADER_SIZE + LORA_DATA_MAX + LORA_TAG_SIZE)

/** Packets that are remembered, so that one which comes again is known. */
#define LORA_SEEN               32U

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief What a call returns.
 */
typedef enum
{
    LORA_ERR_NONE        = 0,  /**< Done. For lora_send(): the other node has it.                  */
    LORA_ERR_INVALID     = 1,  /**< No init, an SPI set up wrong, or a value out of range.         */
    LORA_ERR_BUSY        = 2,  /**< A message is still on its way.                                 */
    LORA_ERR_TIMEOUT     = 3,  /**< No message came in that time, or the air never got free.       */
    LORA_ERR_NO_ANSWER   = 4,  /**< The other node did not answer any try.                         */
    LORA_ERR_KEY         = 5,  /**< LORA_USE_KEY is on, and lora_set_key() was not called.         */
    LORA_ERR_SPI         = 6,  /**< The HAL refused or timed out a transfer.                       */
    LORA_ERR_NO_DEVICE   = 7,  /**< The chip does not answer, or is another one.                   */
    LORA_ERR_CRYSTAL     = 8,  /**< The chip has no clock: LORA_TCXO_MV does not fit the module.   */
    LORA_ERR_DEVICE      = 9,  /**< The chip did not do what it was told.                          */
    LORA_ERR_UNSUPPORTED = 10, /**< This chip cannot do that, or a relay with LORA_HOPS 0.         */
    LORA_ERR_MUTEX       = 11, /**< The RTOS could not create or take the mutex.                   */

} lora_err_t;

/*****************************************************************************************************/
/**
 * @brief Where the antenna has to be, for lora_antenna_cb().
 */
typedef enum
{
    LORA_ANTENNA_OFF     = 0, /**< Nowhere, the chip sleeps. */
    LORA_ANTENNA_RECEIVE = 1, /**< At the receiver.          */
    LORA_ANTENNA_SEND    = 2, /**< At the output.            */

} lora_antenna_t;

/*****************************************************************************************************/
/**
 * @brief A message that came in.
 */
typedef struct
{
    int16_t rssi;                     /**< How strong it was, in dBm.                             */
    int8_t  snr;                      /**< How far above the noise, in dB. May be negative.       */
    uint8_t from;                     /**< The node that sent it.                                 */
    uint8_t to;                       /**< This node, or LORA_ALL.                                */
    uint8_t hops;                     /**< The relays it came through.                            */
    uint8_t len;                      /**< The bytes in data.                                     */
    uint8_t data[LORA_DATA_MAX + 1U]; /**< What was sent, with a 0 after it, so text is a string. */

} lora_message_t;

/*****************************************************************************************************/
/**
 * @brief How the radio is doing.
 */
typedef struct
{
    uint32_t air_ms; /**< How long this node has been sending since lora_init(), relayed ones too. */
    int16_t  rssi;   /**< How strong the last packet for this node was, in dBm.                    */
    int8_t   snr;    /**< And how far above the noise, in dB.                                      */

} lora_data_t;

/*****************************************************************************************************/
/**
 * @brief How the chip is set.
 */
typedef struct
{
    uint32_t frequency; /**< In Hz.                                */
    uint32_t bandwidth; /**< In Hz.                                */
    int8_t   power;     /**< In dBm.                               */
    uint8_t  spreading; /**< The spreading factor, 7 to 12.        */
    uint8_t  coding;    /**< The coding rate, 5 for 4/5, up to 8.  */
    uint8_t  sync_word; /**< 0x12, or 0x34 for LoRaWAN.            */

} lora_settings_t;

/*****************************************************************************************************/
/**
 * @brief The message that goes out.
 */
typedef struct
{
    uint32_t   due;                 /**< When it may go, or until when its answer can come. */
    lora_err_t result;              /**< How the last one ended.                            */
#if (LORA_USE_KEY != 0)
    uint32_t   tag;                 /**< Half of its tag, which the answer has in its own.  */
#endif
    uint16_t   id;                  /**< Its number.                                        */
    uint8_t    state;               /**< None, ready, or waiting for the answer.            */
    bool       waited;              /**< lora_send() waits for it.                          */
    uint8_t    to;                  /**< The node it is for.                                */
    uint8_t    len;                 /**< The bytes in data.                                 */
    uint8_t    tries;               /**< How often no answer came.                          */
    uint8_t    attempt;             /**< How often it was sent.                             */
    uint8_t    hops;                /**< The relays it may go through this time.            */
    uint8_t    renewals;            /**< How often the other node wanted a new session.     */
    uint8_t    data[LORA_DATA_MAX]; /**< What to send.                                      */

} lora_job_t;

/*****************************************************************************************************/
/**
 * @brief A packet that waits for its turn on the air: an answer, or one to relay.
 */
typedef struct
{
    uint32_t since;                 /**< When it was put here.                */
    bool     urgent;                /**< An answer, which goes before others. */
    uint8_t  len;                   /**< Its bytes. 0: no packet.             */
    uint8_t  frame[LORA_FRAME_MAX]; /**< The packet.                          */

} lora_packet_t;

/*****************************************************************************************************/
/**
 * @brief What is known of another node.
 */
typedef struct
{
#if (LORA_USE_KEY != 0)
    uint32_t out;   /**< The session it gave this node. 0: none yet.            */
    uint32_t in;    /**< The session this node gave it. 0: none yet.            */
    uint16_t first; /**< The number of its first message in that session.       */
    uint16_t last;  /**< And of its last one.                                   */
    bool     fresh; /**< No message of it came in that session yet.             */
#endif
    bool     known; /**< It is one. The rest of the list is empty.              */
    uint8_t  node;  /**< Its number.                                            */
    uint8_t  hops;  /**< The relays between it and this node.                   */

} lora_peer_t;

/*****************************************************************************************************/
/**
 * @brief What the library keeps for itself. Not yours to read or to change.
 */
typedef struct
{
    osal_mutex_t      mutex;                   /**< Held for each step.                       */
    osal_mutex_t      sender;                  /**< Held until lora_send() has its result.    */
    bool              ready;                   /**< false until lora_init() works.            */
    lora_settings_t   settings;                /**< How the chip is set.                      */
    lora_err_t        bus_err;                 /**< The first transfer that went wrong.       */
    lora_err_t        fault;                   /**< Why the chip was given up.                */
    lora_err_t        result;                  /**< How the last lora_send_nb() ended.        */
    uint32_t          noise;                   /**< The state of the random numbers.          */
    uint32_t          start;                   /**< When the radio began what it does.        */
    uint32_t          limit;                   /**< The longest that can take.                */
    uint32_t          hold;                    /**< When the last packet was heard.           */
    uint32_t          hold_ms;                 /**< How long nothing is sent after that.      */
    uint32_t          looked;                  /**< When the chip was looked at last.         */
    uint32_t          incoming_start;          /**< When a packet began to come in.           */
    uint32_t          incoming_ms;             /**< The longest until it goes on, or is over. */
    uint8_t           version;                 /**< The chip's own number, for SX127x.        */
    uint8_t           radio;                   /**< What the radio does.                      */
    uint8_t           turn;                    /**< Whose turn it is on the air.              */
    uint8_t           taken;                   /**< How often the air was not free.           */
    bool              incoming;                /**< A packet comes in.                        */
    bool              relay;                   /**< This node repeats for others.             */
    uint8_t           node;                    /**< The number of this node.                  */
    uint8_t           inbox_first;             /**< The oldest message in inbox.              */
    uint8_t           inbox_count;             /**< How many there are.                       */
    lora_job_t        job;                     /**< The message that goes out.                */
    lora_message_t    inbox[LORA_INBOX];       /**< The messages that came in.                */
    uint8_t           frame[LORA_FRAME_MAX];   /**< The packet that comes in or goes out.     */
#if (LORA_USE_NETWORK != 0)
    uint8_t           seen_next;               /**< Where the next one goes in seen.          */
    uint32_t          seen[LORA_SEEN];         /**< Packets that were here already.           */
    lora_packet_t     outbox[LORA_OUTBOX];     /**< Answers, and packets to relay.            */
    lora_peer_t       peers[LORA_PEERS];       /**< The other nodes, the last one met first.  */
#endif
#if (LORA_USE_KEY != 0)
    bool              has_key;                 /**< lora_set_key() was called.                */
    uint8_t           key_tag[LORA_KEY_SIZE];  /**< Proves a message.                         */
    uint8_t           key_data[LORA_KEY_SIZE]; /**< Hides it.                                 */
#endif

} lora_priv_t;

/*****************************************************************************************************/
/**
 * @brief The radio. There is one, lora.
 */
typedef struct
{
    lora_data_t data; /**< For you to read.   */
    lora_priv_t priv; /**< The library's own. */

} lora_t;

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

/** The radio. */
extern lora_t lora;

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Set up the radio as lora_config.h says, and listen. node: its number, 0 to 254.
 */
lora_err_t lora_init(uint8_t node);

/*****************************************************************************************************/
/**
 * @brief Move to another frequency, in Hz.
 */
lora_err_t lora_set_frequency(uint32_t hz);

/*****************************************************************************************************/
/**
 * @brief Send with another power, in dBm.
 */
lora_err_t lora_set_power(int8_t dbm);

/*****************************************************************************************************/
/**
 * @brief Change the range: LORA_RANGE_FAST, LORA_RANGE_NORMAL or LORA_RANGE_FAR.
 */
lora_err_t lora_set_range(uint8_t range);

/*****************************************************************************************************/
/**
 * @brief Set spreading factor, bandwidth in Hz and coding rate, for a device that has its own.
 */
lora_err_t lora_set_modem(uint8_t spreading, uint32_t bandwidth, uint8_t coding);

/*****************************************************************************************************/
/**
 * @brief Set the sync word, for a device that has another one than 0x12.
 */
lora_err_t lora_set_sync_word(uint8_t sync_word);

#if (LORA_USE_KEY != 0)
/*****************************************************************************************************/
/**
 * @brief Set the key, 16 bytes that are the same in all nodes.
 */
lora_err_t lora_set_key(const uint8_t key[LORA_KEY_SIZE]);

#endif
#if (LORA_USE_NETWORK != 0)
/*****************************************************************************************************/
/**
 * @brief Repeat what other nodes send, so it reaches further, or stop that.
 */
lora_err_t lora_set_relay(bool on);

#endif
/*****************************************************************************************************/
/**
 * @brief Send a message, and wait until the other node has it. LORA_ALL: to all, without an answer.
 */
lora_err_t lora_send(uint8_t to, const void *data, uint8_t len);

/*****************************************************************************************************/
/**
 * @brief Take the next message that came in, and wait for one up to timeout_ms.
 */
lora_err_t lora_receive(lora_message_t *message, uint32_t timeout_ms);

/*****************************************************************************************************/
/**
 * @brief Begin to send a message, and return at once. lora_process() does the rest.
 */
lora_err_t lora_send_nb(uint8_t to, const void *data, uint8_t len);

/*****************************************************************************************************/
/**
 * @brief Move the radio one step, and say how the message of lora_send_nb() goes.
 */
lora_err_t lora_process(void);

/*****************************************************************************************************/
/**
 * @brief Put the chip to sleep, until the next lora_send() or lora_receive().
 */
lora_err_t lora_sleep(void);

/*****************************************************************************************************/
/**
 * @brief How long a message with len bytes of data is on the air, in milliseconds.
 */
uint32_t lora_air_time_ms(uint8_t len);

/*****************************************************************************************************/
/**
 * @brief Write one of your own if pins of the STM32 move the module's antenna switch.
 */
void lora_antenna_cb(lora_antenna_t antenna);

#ifdef __cplusplus
}
#endif

#endif /* LORA_H */
