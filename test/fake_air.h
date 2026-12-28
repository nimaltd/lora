/**
 * @file        fake_air.h
 * @brief       The air of the tests: some nodes, each with a chip, and who hears whom.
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
 * @note        Every node runs the real library. There is one global lora in it, so the
 *              air keeps one of these for each node and puts the right one in place
 *              before that node runs.
 */

#ifndef FAKE_AIR_H
#define FAKE_AIR_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <stdbool.h>
#include <stdint.h>

#include "fake_chip.h"
#include "lora.h"

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define AIR_NODES               5U
#define AIR_NOBODY              255U
#define AIR_PACKETS             4000U
#define AIR_GOT                 40U

/** How long osal_pause() takes: a tick with an RTOS, next to nothing without one. */
#ifndef AIR_PAUSE_US
#define AIR_PAUSE_US            1000U
#endif

/** How strong a node hears another one, if a test does not say it. */
#define AIR_RSSI                (-80)

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief A packet that is or was on the air.
 */
typedef struct
{
    uint8_t      from;      /**< The node that sends it.             */
    uint8_t      len;       /**< Its bytes.                          */
    uint8_t      data[256]; /**< They.                               */
    chip_radio_t radio;     /**< How the chip was set.               */
    uint64_t     start;     /**< When it began, in us.               */
    uint64_t     header;    /**< When its header was over.           */
    uint64_t     end;       /**< When it was over.                   */
    bool         begun;     /**< Those who hear it have its header.  */
    bool         over;      /**< And all of it.                      */
    bool         cut;       /**< The chip lost its supply meanwhile. */

} air_packet_t;

/*****************************************************************************************************/
/**
 * @brief A node.
 */
typedef struct
{
    chip_t            chip;         /**< The chip on it.                                */
    lora_t            lora;         /**< What the library keeps, while another runs.    */
    void              (*app)(void); /**< What it does, or NULL if the test does it.     */
    uint32_t          every_ms;     /**< How often.                                     */
    uint64_t          next;         /**< When it does it next, in us.                   */
    uint32_t          ticks;        /**< How far its clock is ahead, in ms.             */
    lora_message_t    got[AIR_GOT]; /**< The messages air_receive() took.               */
    uint32_t          got_count;    /**< How many.                                      */
    lora_antenna_t    antenna;      /**< Where lora_antenna_cb() put the antenna.       */

} air_node_t;

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

extern air_node_t   air_nodes[AIR_NODES];
extern air_packet_t air_packets[AIR_PACKETS];
extern uint32_t     air_count;     /**< The packets that were sent, all together.             */
extern uint64_t     air_now;       /**< The time, in us.                                      */
extern uint8_t      air_node;      /**< The node that runs, or AIR_NOBODY.                    */
extern int16_t      air_rssi[AIR_NODES][AIR_NODES]; /**< [from][to], 0: not at all.           */

/** Set by a test: false if a node does not get this packet. */
extern bool (*air_gets)(const air_packet_t *packet, uint8_t node);

/** The errors the RTOS answers with, and the time one osal_pause() takes. */
extern osal_err_t air_create_err;
extern osal_err_t air_lock_err;
extern uint32_t   air_lock_after;  /**< Locks that work before air_lock_err.                  */
extern uint32_t   air_pause_us;
extern uint32_t   air_pauses;      /**< How often it was called.                              */
extern void       (*air_thread)(void); /**< Another thread, which runs while a call waits.     */

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Begin anew: all nodes with a new chip, in reach of each other, and none is set up.
 */
void air_start(void);

/*****************************************************************************************************/
/**
 * @brief From now on the library is the one of that node.
 */
void air_on(uint8_t node);

/*****************************************************************************************************/
/**
 * @brief Set up nodes 0 to count - 1. All but node 0 run air_receive() each millisecond.
 */
void air_begin(uint8_t count);

/*****************************************************************************************************/
/**
 * @brief How strong two nodes hear each other. 0: not at all.
 */
void air_link(uint8_t a, uint8_t b, int16_t rssi);

/*****************************************************************************************************/
/**
 * @brief Let time go on.
 */
void air_run(uint32_t ms);

/*****************************************************************************************************/
/**
 * @brief What a node does all the time: take the messages that come in, into got.
 */
void air_receive(void);

/*****************************************************************************************************/
/**
 * @brief Is somebody on the air that the node hears, on the frequency its chip is set to?
 */
bool air_is_taken(uint8_t node, uint64_t from, uint64_t to);

/*****************************************************************************************************/
/**
 * @brief The chip of a node begins to send. Returns when it is over.
 */
uint64_t air_send(uint8_t node, const uint8_t *data, uint8_t len);

/*****************************************************************************************************/
/**
 * @brief How long a symbol is, in us.
 */
double air_symbol_us(const chip_radio_t *radio);

/*****************************************************************************************************/
/**
 * @brief How long a packet is on the air, in us. From the formula of the datasheets.
 */
double air_time_us(const chip_radio_t *radio, uint8_t len);

#endif /* FAKE_AIR_H */
