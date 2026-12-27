/**
 * @file        lora_priv.h
 * @brief       What the files of lora share. Not for your code: include lora.h.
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

#ifndef LORA_PRIV_H
#define LORA_PRIV_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include "lora.h"

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* The sync word of everyone who is not LoRaWAN, and the coding rate, 4/5. */
#define LORA_SYNC_WORD          0x12U
#define LORA_CODING             5U

/* Symbols before each packet, by which the others find it. */
#define LORA_PREAMBLE           8U

/* From here on it is the 2.4 GHz band: other bandwidths, and another output of the chip. */
#define LORA_HIGH_BAND(hz)      ((hz) > 1000000000U)

/* Nodes that want to send at once spread out over that many places. */
#define LORA_WINDOW_PLACES      8U

/* What lora_chip_poll() tells. */
#define LORA_EVENT_SENT         0x01U   /* The packet is out.                           */
#define LORA_EVENT_RECEIVED     0x02U   /* One is in.                                   */
#define LORA_EVENT_BROKEN       0x04U   /* One is in, with a bit wrong.                 */
#define LORA_EVENT_INCOMING     0x08U   /* One began to come in.                        */
#define LORA_EVENT_CHECKED      0x10U   /* The look at the air is over.                 */
#define LORA_EVENT_TAKEN        0x20U   /* And somebody is sending.                     */
#define LORA_EVENT_PREAMBLE     0x40U   /* Something that looks like the start of one.  */

/* These two never come together. A chip that is not there any more seems to say so: 0xFF. */
#define LORA_EVENT_NEVER        (LORA_EVENT_SENT | LORA_EVENT_CHECKED)

/* The states of the message that goes out. */
#define LORA_JOB_NONE           0U
#define LORA_JOB_READY          1U      /* Waits for its turn.                          */
#define LORA_JOB_ANSWER         2U      /* Is out, and waits for the answer.            */

/* The bytes of a packet. */
#define LORA_AT_NETWORK         0U
#define LORA_AT_FLAGS           1U      /* What it is, and how often it was sent.       */
#define LORA_AT_TO              2U
#define LORA_AT_FROM            3U
#define LORA_AT_ID              4U      /* Its number, two bytes, the lower one first.  */
#define LORA_AT_HOPS            6U      /* Relays: used in the upper half, then allowed. */
#define LORA_AT_DATA            7U

/* What a packet is, in its flags. The upper half of them counts how often it was sent. */
#define LORA_FLAG_TYPE          0x03U
#define LORA_FLAG_DATA          0x00U
#define LORA_FLAG_ACK           0x01U   /* The other node has it.                       */
#define LORA_FLAG_HELLO         0x02U   /* It has not: send again, with this session.   */
#define LORA_FLAG_MODE          0x04U   /* The bit that LORA_FLAG_SECURE sets.          */
#define LORA_FLAG_ATTEMPT       0xF0U

/* In the flags: it is encrypted, as all packets of this node are, or none. */
#if (LORA_USE_KEY != 0)
#define LORA_FLAG_SECURE        0x04U
#else
#define LORA_FLAG_SECURE        0x00U
#endif

/* The code of LORA_TCXO_MV, the same in all chips that feed one. */
#define LORA_TCXO_CODE          ((LORA_TCXO_MV == 1600) ? 0U : (LORA_TCXO_MV == 1700) ? 1U : \
                                 (LORA_TCXO_MV == 1800) ? 2U : (LORA_TCXO_MV == 2200) ? 3U : \
                                 (LORA_TCXO_MV == 2400) ? 4U : (LORA_TCXO_MV == 2700) ? 5U : \
                                 (LORA_TCXO_MV == 3000) ? 6U : 7U)

/* The time a TCXO gets to start. */
#define LORA_TCXO_US            5000U

/* A chip counts the bands it is calibrated for in steps of 4 MHz. One step more on each side. */
#define LORA_IMAGE_FIRST(hz)    ((uint8_t)(((hz) / 4000000U) - 1U))
#define LORA_IMAGE_LAST(hz)     ((uint8_t)(((hz) / 4000000U) + 2U))

/* The parts of a longer number, for a command. */
#define LORA_BYTE(value, n)     ((uint8_t)((uint32_t)(value) >> (8U * (n))))

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief A bandwidth, and what the chip calls it. A list of them ends with { 0U, 0U }.
 */
typedef struct
{
    uint32_t hz;   /**< In Hz.          */
    uint8_t  code; /**< The chip's code. */

} lora_bandwidth_t;

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

/** The SPI, which CubeMX has in main.c or spi.c. main.h does not name it. */
extern SPI_HandleTypeDef LORA_SPI;

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/* lora_bus.c, the SPI and the pins. */

/*****************************************************************************************************/
/**
 * @brief Give the chip a reset, and wait until it is up.
 */
void lora_bus_reset(void);

/*****************************************************************************************************/
/**
 * @brief Wait until the chip takes a command.
 */
void lora_bus_ready(uint32_t timeout_ms);

/*****************************************************************************************************/
/**
 * @brief Send a command and what belongs to it.
 */
void lora_bus_send(const uint8_t *head, uint8_t head_len, const uint8_t *data, uint8_t len);

/*****************************************************************************************************/
/**
 * @brief Send a command and take the answer, in the same transfer.
 */
void lora_bus_get(const uint8_t *head, uint8_t head_len, uint8_t *data, uint8_t len);

/*****************************************************************************************************/
/**
 * @brief The first thing that went wrong since the last call, and forget it.
 */
lora_err_t lora_bus_result(void);

/* The file of the chip: lora_sx127x.c, lora_sx126x.c, lora_sx128x.c or lora_lr11xx.c. */

/*****************************************************************************************************/
/**
 * @brief Set up the chip from nothing, as lora.priv.settings says.
 */
lora_err_t lora_chip_start(void);

/*****************************************************************************************************/
/**
 * @brief The chip's code of a bandwidth, or LORA_ERR_UNSUPPORTED.
 */
lora_err_t lora_chip_bandwidth(uint8_t spreading, uint32_t bandwidth, uint8_t *code);

/*****************************************************************************************************/
/**
 * @brief Listen, until told otherwise.
 */
lora_err_t lora_chip_listen(void);

/*****************************************************************************************************/
/**
 * @brief Look whether somebody is sending.
 */
lora_err_t lora_chip_check(void);

/*****************************************************************************************************/
/**
 * @brief Send a packet.
 */
lora_err_t lora_chip_send(const uint8_t *frame, uint8_t len);

/*****************************************************************************************************/
/**
 * @brief Ask what happened since the last time, as LORA_EVENT_ bits.
 */
lora_err_t lora_chip_poll(uint8_t *events);

/*****************************************************************************************************/
/**
 * @brief Take the packet that came in. len is 0 if it is longer than LORA_FRAME_MAX.
 */
lora_err_t lora_chip_read(uint8_t *frame, uint8_t *len, int16_t *rssi, int8_t *snr);

/*****************************************************************************************************/
/**
 * @brief Ask whether the chip still listens. One that lost its supply for a moment does not.
 */
lora_err_t lora_chip_listening(bool *yes);

/*****************************************************************************************************/
/**
 * @brief Put the chip to sleep. Only lora_chip_start() wakes it.
 */
lora_err_t lora_chip_sleep(void);

/*****************************************************************************************************/
/**
 * @brief A number from the noise of the receiver. The chip listens before and after it.
 */
lora_err_t lora_chip_noise(uint32_t *noise);

/* lora.c */

/*****************************************************************************************************/
/**
 * @brief A random number below limit.
 */
uint32_t lora_random(uint32_t limit);

/*****************************************************************************************************/
/**
 * @brief Whether the symbols are so long that the chip needs its low data rate mode.
 */
bool lora_slow(void);

/*****************************************************************************************************/
/**
 * @brief How long a packet of len bytes is on the air, in milliseconds.
 */
uint32_t lora_packet_ms(uint8_t len);

/*****************************************************************************************************/
/**
 * @brief The time over which nodes that want to send at once spread out, in milliseconds.
 */
uint32_t lora_window_ms(void);

/*****************************************************************************************************/
/**
 * @brief Has that time come?
 */
bool lora_due(uint32_t when);

/*****************************************************************************************************/
/**
 * @brief Put a message into the inbox. false: there is no room.
 */
bool lora_deliver(const lora_message_t *about, const uint8_t *data);

/*****************************************************************************************************/
/**
 * @brief The message that goes out has come to its end.
 */
void lora_job_end(lora_err_t result);

#if (LORA_USE_NETWORK != 0)

/* lora_net.c, the network. */

/*****************************************************************************************************/
/**
 * @brief Make the packet of the message that goes out, in lora.priv.frame, and return its length.
 */
uint8_t lora_net_frame(void);

/*****************************************************************************************************/
/**
 * @brief How long the answer to that packet may take, in milliseconds.
 */
uint32_t lora_net_answer_ms(void);

/*****************************************************************************************************/
/**
 * @brief How long to be quiet after a message for another node, so its answer gets through.
 */
uint32_t lora_net_quiet_ms(void);

/*****************************************************************************************************/
/**
 * @brief Do what the packet in lora.priv.frame asks for.
 */
void lora_net_in(uint8_t len, int16_t rssi, int8_t snr);

#endif
#if (LORA_USE_KEY != 0)

/* lora_key.c, the encryption. */

/*****************************************************************************************************/
/**
 * @brief AES-128: encrypt one block of 16 bytes where it is.
 */
void lora_aes(const uint8_t key[LORA_KEY_SIZE], uint8_t block[LORA_KEY_SIZE]);

/*****************************************************************************************************/
/**
 * @brief Make a session: a random number, never 0.
 */
uint32_t lora_session(void);

/*****************************************************************************************************/
/**
 * @brief Encrypt a packet and put its tag after it. Returns the new length.
 */
uint8_t lora_seal(uint8_t *frame, uint8_t len, uint32_t session);

/*****************************************************************************************************/
/**
 * @brief Decrypt a packet, and check that it is from someone with the key. len: without the tag.
 */
bool lora_open(uint8_t *frame, uint8_t *len, uint32_t session);

/*****************************************************************************************************/
/**
 * @brief Four bytes of a packet as a number, the lowest one first.
 */
uint32_t lora_number(const uint8_t *bytes);

#endif

#endif /* LORA_PRIV_H */
