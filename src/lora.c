/**
 * @file        lora.c
 * @brief       LoRa radio: what you call, and what the radio does step by step.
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

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include "lora_priv.h"
#include <stddef.h>
#include <string.h>

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* What the radio does. */
#define LORA_RADIO_OFF          0U      /* Nothing, it sleeps.                          */
#define LORA_RADIO_LISTEN       1U
#define LORA_RADIO_CHECK        2U      /* Looks whether somebody else is sending.      */
#define LORA_RADIO_SEND         3U
#define LORA_RADIO_LOST         4U      /* The chip does not answer any more.           */

/* Whose packet is next: a place in the outbox, or one of these. */
#define LORA_TURN_JOB           254U
#define LORA_TURN_NONE          255U

/* Times, in milliseconds. */
#define LORA_LOOK_MS            5000U   /* From one look at the chip to the next.       */
#define LORA_RETRY_MS           10000U  /* From one try to get it back to the next.     */
#define LORA_LATE_MS            100U    /* What a chip may take longer than it should.  */
#define LORA_START_SYMBOLS      (LORA_PREAMBLE + 13U)   /* The preamble and the header. */

/* The air is not free that many times one after another: it is noise. Send anyway. */
#define LORA_TAKEN_MAX          20U

/* The longest packets a message waits for free air. After that it is given up. */
#define LORA_PATIENCE           20U

/* Symbols from 16 ms on need the chip's low data rate mode, on both sides. */
#define LORA_LONG_SYMBOL_US     16000U

/* How long one place in the window is: as many symbols as it takes to notice that somebody else
   began, and the time of the loop. */
#define LORA_PLACE_SYMBOLS      8U
#define LORA_PLACE_MS           5U

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

lora_t lora;

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static lora_err_t lora_wake(void);
static lora_err_t lora_change_settings(const lora_settings_t *settings);
static lora_err_t lora_range_settings(uint8_t range, lora_settings_t *settings);
static bool       lora_is_sending(void);
static lora_err_t lora_can_send(uint8_t to, uint32_t len);
static lora_err_t lora_begin(uint8_t to, const void *data, uint8_t len, bool waited);
static lora_err_t lora_advance(bool waited);
static lora_err_t lora_take(lora_message_t *message);
static void       lora_step(void);
static void       lora_listening(uint8_t events);
static void       lora_checking(uint8_t events);
static void       lora_sending(uint8_t events);
static lora_err_t lora_fetch(void);
static void       lora_next(void);
static void       lora_transmit(void);
static void       lora_listen_again(void);
static void       lora_restart(lora_err_t reason);
static void       lora_job_again(lora_err_t reason);
static uint32_t   lora_symbol_us(void);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Set up the radio with the settings of lora_config.h, and listen.
 *
 * @param[in] node  The number of this node, 0 to 254. No other node of the network may have it.
 * @return LORA_ERR_NONE, LORA_ERR_INVALID for an SPI set up wrong, LORA_ERR_NO_DEVICE,
 *         LORA_ERR_CRYSTAL, LORA_ERR_UNSUPPORTED, LORA_ERR_SPI or LORA_ERR_MUTEX.
 */
lora_err_t lora_init(uint8_t node)
{
    lora_settings_t settings = { LORA_FREQUENCY, 0U, LORA_POWER, 0U, LORA_CODING, LORA_SYNC_WORD };
    uint32_t noise = 0U;
    lora_err_t err = LORA_ERR_INVALID;

    /* Runs once. A check that fails breaks out to the one return at the end. */
    do
    {
        if ((LORA_SPI.Init.Mode != SPI_MODE_MASTER) ||
            (LORA_SPI.Init.Direction != SPI_DIRECTION_2LINES) ||
            (LORA_SPI.Init.DataSize != SPI_DATASIZE_8BIT) ||
            (LORA_SPI.Init.CLKPolarity != SPI_POLARITY_LOW) ||
            (LORA_SPI.Init.CLKPhase != SPI_PHASE_1EDGE))
        {
            break;
        }

#if (LORA_USE_NETWORK != 0)
        if (node == LORA_ALL)
        {
            break;
        }
#endif

        /* Not the two in front of ready: they are mutexes, which may be real ones by now. */
        memset(&lora.data, 0, sizeof(lora.data));
        memset(&lora.priv.ready, 0, sizeof(lora.priv) - offsetof(lora_priv_t, ready));
        (void)lora_range_settings(LORA_RANGE, &settings);
        lora.priv.settings = settings;
        lora.priv.node     = node;

        if ((osal_mutex_create(&lora.priv.mutex) != OSAL_ERR_NONE) ||
            (osal_mutex_create(&lora.priv.sender) != OSAL_ERR_NONE))
        {
            err = LORA_ERR_MUTEX;
        }
        else
        {
            err = lora_wake();
        }

        if (err == LORA_ERR_NONE)
        {
            err = lora_chip_noise(&noise);
        }

        /* Two nodes that start together must not do the same from then on. */
        lora.priv.noise  = noise ^ (((uint32_t)node + 1U) * 0x9E3779B9U) ^ HAL_GetTick();
        lora.priv.noise |= 1U;
        lora.priv.job.id = (uint16_t)lora_random(65536U);

        /* Every other call asks for this first. */
        lora.priv.ready = (err == LORA_ERR_NONE);
    }
    while (false);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Move to another frequency.
 *
 * @param[in] hz  In Hz. All nodes must be on the same one.
 * @return LORA_ERR_NONE, LORA_ERR_INVALID, LORA_ERR_BUSY while anything waits to be sent, or what the
 *         chip says.
 */
lora_err_t lora_set_frequency(uint32_t hz)
{
    lora_settings_t settings;
    lora_err_t err = LORA_ERR_MUTEX;

    if (!lora.priv.ready)
    {
        err = LORA_ERR_INVALID;
    }
    else if (osal_mutex_lock(&lora.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        settings = lora.priv.settings;
        settings.frequency = hz;
        err = lora_change_settings(&settings);
        osal_mutex_unlock(&lora.priv.mutex);
    }
    else
    {
        /* It stays at LORA_ERR_MUTEX. */
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send with another power.
 *
 * @param[in] dbm  In dBm, in the limits listed in lora_config.h.
 * @return LORA_ERR_NONE, LORA_ERR_INVALID, LORA_ERR_BUSY while anything waits to be sent, or what the
 *         chip says.
 */
lora_err_t lora_set_power(int8_t dbm)
{
    lora_settings_t settings;
    lora_err_t err = LORA_ERR_MUTEX;

    if (!lora.priv.ready)
    {
        err = LORA_ERR_INVALID;
    }
    else if (osal_mutex_lock(&lora.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        settings = lora.priv.settings;
        settings.power = dbm;
        err = lora_change_settings(&settings);
        osal_mutex_unlock(&lora.priv.mutex);
    }
    else
    {
        /* It stays at LORA_ERR_MUTEX. */
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Change the range.
 *
 * @param[in] range  LORA_RANGE_FAST, LORA_RANGE_NORMAL or LORA_RANGE_FAR, the same in all nodes.
 * @return LORA_ERR_NONE, LORA_ERR_INVALID, LORA_ERR_UNSUPPORTED for an LLCC68 and LORA_RANGE_FAR,
 *         LORA_ERR_BUSY while anything waits to be sent, or what the chip says.
 */
lora_err_t lora_set_range(uint8_t range)
{
    lora_settings_t settings;
    lora_err_t err = LORA_ERR_MUTEX;

    if (!lora.priv.ready)
    {
        err = LORA_ERR_INVALID;
    }
    else if (osal_mutex_lock(&lora.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        settings = lora.priv.settings;
        err = lora_range_settings(range, &settings);

        if (err == LORA_ERR_NONE)
        {
            err = lora_change_settings(&settings);
        }

        osal_mutex_unlock(&lora.priv.mutex);
    }
    else
    {
        /* It stays at LORA_ERR_MUTEX. */
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Set spreading factor, bandwidth and coding rate, for a device that has its own.
 *
 * @param[in] spreading  7 to 12. One more is twice as slow, and reaches further.
 * @param[in] bandwidth  In Hz: 62500, 125000, 250000 or 500000. At 2.4 GHz 203125, 406250, 812500, and
 *                       with an SX128x 1625000.
 * @param[in] coding     5 to 8, for a coding rate of 4/5 to 4/8.
 * @return LORA_ERR_NONE, LORA_ERR_INVALID, LORA_ERR_UNSUPPORTED if this chip cannot do it,
 *         LORA_ERR_BUSY while anything waits to be sent, or what the chip says.
 */
lora_err_t lora_set_modem(uint8_t spreading, uint32_t bandwidth, uint8_t coding)
{
    lora_settings_t settings;
    lora_err_t err = LORA_ERR_MUTEX;

    if (!lora.priv.ready)
    {
        err = LORA_ERR_INVALID;
    }
    else if (osal_mutex_lock(&lora.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        settings = lora.priv.settings;
        settings.spreading = spreading;
        settings.bandwidth = bandwidth;
        settings.coding    = coding;
        err = lora_change_settings(&settings);
        osal_mutex_unlock(&lora.priv.mutex);
    }
    else
    {
        /* It stays at LORA_ERR_MUTEX. */
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Set the sync word, for a device that has another one than 0x12.
 *
 * @param[in] sync_word  The word, as an SX127x has it. 0x34 is LoRaWAN's.
 * @return LORA_ERR_NONE, LORA_ERR_INVALID before lora_init(), LORA_ERR_BUSY while anything waits to be
 *         sent, or what the chip says.
 */
lora_err_t lora_set_sync_word(uint8_t sync_word)
{
    lora_settings_t settings;
    lora_err_t err = LORA_ERR_MUTEX;

    if (!lora.priv.ready)
    {
        err = LORA_ERR_INVALID;
    }
    else if (osal_mutex_lock(&lora.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        settings = lora.priv.settings;
        settings.sync_word = sync_word;
        err = lora_change_settings(&settings);
        osal_mutex_unlock(&lora.priv.mutex);
    }
    else
    {
        /* It stays at LORA_ERR_MUTEX. */
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send a message, and wait until the other node has it.
 *
 * @param[in] to    The node it is for, or LORA_ALL for all: then nobody answers, and it only waits
 *                  until the message is out. Without the network it is not used.
 * @param[in] data  The bytes, or NULL if len is 0.
 * @param[in] len   How many, up to LORA_DATA_MAX. With 0 it only asks whether the node is there.
 * @return LORA_ERR_NONE, LORA_ERR_NO_ANSWER after LORA_TRIES tries, LORA_ERR_TIMEOUT if the air never
 *         got free, LORA_ERR_INVALID, LORA_ERR_KEY, LORA_ERR_MUTEX, or what the chip says.
 */
lora_err_t lora_send(uint8_t to, const void *data, uint8_t len)
{
    lora_err_t err = LORA_ERR_INVALID;

    assert_param((data != NULL) || (len == 0U));

    /* Runs once. A check that fails breaks out to the one return at the end. */
    do
    {
        err = lora_can_send(to, len);
        if (err != LORA_ERR_NONE)
        {
            break;
        }

        if (osal_mutex_lock(&lora.priv.sender, HAL_MAX_DELAY) != OSAL_ERR_NONE)
        {
            err = LORA_ERR_MUTEX;
            break;
        }

        /* No break from here on: the mutex is held, and is given back below. */
        err = lora_begin(to, data, len, true);
        while (err == LORA_ERR_BUSY)
        {
            /* One of lora_send_nb() is still on its way. How it ends is for lora_process(). */
            osal_pause();
            (void)lora_advance(true);
            err = lora_begin(to, data, len, true);
        }

        if (err == LORA_ERR_NONE)
        {
            err = lora_advance(true);
            while (err == LORA_ERR_BUSY)
            {
                osal_pause();
                err = lora_advance(true);
            }
        }

        osal_mutex_unlock(&lora.priv.sender);
    }
    while (false);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Take the next message that came in, and wait for one.
 *
 * @param[out] message     The message. It is not changed if none came.
 * @param[in]  timeout_ms  The longest wait. 0 only looks, HAL_MAX_DELAY waits for ever.
 * @return LORA_ERR_NONE, LORA_ERR_TIMEOUT, LORA_ERR_INVALID before lora_init(), LORA_ERR_KEY,
 *         LORA_ERR_MUTEX, or why the chip does not answer any more.
 */
lora_err_t lora_receive(lora_message_t *message, uint32_t timeout_ms)
{
    uint32_t start = HAL_GetTick();
    lora_err_t err = LORA_ERR_INVALID;

    assert_param(message != NULL);

    if (lora.priv.ready)
    {
        err = lora_take(message);
        while ((err == LORA_ERR_TIMEOUT) &&
               ((timeout_ms == HAL_MAX_DELAY) || ((HAL_GetTick() - start) < timeout_ms)))
        {
            osal_pause();
            err = lora_take(message);
        }

        if ((err == LORA_ERR_TIMEOUT) && (lora.priv.radio == LORA_RADIO_LOST))
        {
            err = lora.priv.fault;
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Begin to send a message, and return at once. lora_process() does the rest.
 *
 * @param[in] to    The node it is for, or LORA_ALL for all. Without the network it is not used.
 * @param[in] data  The bytes, or NULL if len is 0. They are copied.
 * @param[in] len   How many, up to LORA_DATA_MAX. With 0 it only asks whether the node is there.
 * @return LORA_ERR_NONE once it is begun, LORA_ERR_BUSY while another one is on its way,
 *         LORA_ERR_INVALID, LORA_ERR_KEY, LORA_ERR_MUTEX, or what the chip says.
 */
lora_err_t lora_send_nb(uint8_t to, const void *data, uint8_t len)
{
    lora_err_t err = LORA_ERR_INVALID;
    osal_err_t lock = OSAL_ERR_NONE;

    assert_param((data != NULL) || (len == 0U));

    /* Runs once. A check that fails breaks out to the one return at the end. */
    do
    {
        err = lora_can_send(to, len);
        if (err != LORA_ERR_NONE)
        {
            break;
        }

        /* A thread that is in lora_send() has it until its message is through. */
        lock = osal_mutex_lock(&lora.priv.sender, 0U);
        if (lock != OSAL_ERR_NONE)
        {
            err = (lock == OSAL_ERR_TIMEOUT) ? LORA_ERR_BUSY : LORA_ERR_MUTEX;
            break;
        }

        /* No break from here on: the mutex is held, and is given back below. */
        err = lora_begin(to, data, len, false);
        osal_mutex_unlock(&lora.priv.sender);
    }
    while (false);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Move the radio one step: receive, answer, relay and send. Call it, or lora_receive(), often.
 *
 * @return LORA_ERR_BUSY while a message of lora_send_nb() is on its way, then how the last one of
 *         them ended: LORA_ERR_NONE, LORA_ERR_NO_ANSWER, LORA_ERR_TIMEOUT if the air never got free,
 *         or what the chip says. LORA_ERR_INVALID before lora_init().
 */
lora_err_t lora_process(void)
{
    return lora_advance(false);
}

/*****************************************************************************************************/
/**
 * @brief Put the chip to sleep, until the next lora_send() or lora_receive().
 *
 * @return LORA_ERR_NONE, LORA_ERR_INVALID before lora_init(), LORA_ERR_BUSY while anything waits to be
 *         sent, LORA_ERR_MUTEX, or what the chip says.
 */
lora_err_t lora_sleep(void)
{
    lora_err_t err = LORA_ERR_MUTEX;

    if (!lora.priv.ready)
    {
        err = LORA_ERR_INVALID;
    }
    else if (osal_mutex_lock(&lora.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        if (lora_is_sending())
        {
            err = LORA_ERR_BUSY;
        }
        else if (lora.priv.radio == LORA_RADIO_OFF)
        {
            /* A command would wake it. */
            err = LORA_ERR_NONE;
        }
        else
        {
            err = lora_chip_sleep();
            lora_antenna_cb(LORA_ANTENNA_OFF);
            lora.priv.radio = LORA_RADIO_OFF;
        }

        osal_mutex_unlock(&lora.priv.mutex);
    }
    else
    {
        /* It stays at LORA_ERR_MUTEX. */
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief How long a message with len bytes of data is on the air, each time it is sent.
 *
 * @param[in] len  Bytes of data.
 * @return The time in milliseconds, with what the library adds to the message.
 */
uint32_t lora_air_time_ms(uint8_t len)
{
    uint32_t bytes = LORA_HEADER_SIZE + (uint32_t)len + LORA_TAG_SIZE;

    return (lora.priv.ready) ? lora_packet_ms((bytes < 255U) ? (uint8_t)bytes : 255U) : 0U;
}

/*****************************************************************************************************/
/**
 * @brief Write one of your own if pins of the STM32 move the module's antenna switch.
 *
 * @param[in] antenna  Where the antenna has to be from now on.
 */
__weak void lora_antenna_cb(lora_antenna_t antenna)
{
    (void)antenna;
}

/*****************************************************************************************************/
/**
 * @brief A random number below limit.
 *
 * @param[in] limit  Up to 2^31.
 * @return 0 to limit - 1, or 0 if limit is 0.
 */
uint32_t lora_random(uint32_t limit)
{
    /* Marsaglia's xorshift. It never gets to 0 from anything else. */
    lora.priv.noise ^= lora.priv.noise << 13;
    lora.priv.noise ^= lora.priv.noise >> 17;
    lora.priv.noise ^= lora.priv.noise << 5;

    return (limit != 0U) ? (lora.priv.noise % limit) : 0U;
}

/*****************************************************************************************************/
/**
 * @brief Whether the symbols are so long that the chip needs its low data rate mode.
 *
 * @return true if they are.
 */
bool lora_slow(void)
{
    /* An SX128x decides that itself, by the spreading factor alone. */
    return LORA_HIGH_BAND(lora.priv.settings.frequency) ? (lora.priv.settings.spreading > 10U)
                                                        : (lora_symbol_us() >= LORA_LONG_SYMBOL_US);
}

/*****************************************************************************************************/
/**
 * @brief How long a packet is on the air. The formula is the one of the datasheets.
 *
 * @param[in] len  Its bytes, with everything.
 * @return The time in milliseconds, rounded up.
 */
uint32_t lora_packet_ms(uint8_t len)
{
    uint32_t spreading = lora.priv.settings.spreading;
    /* 44: a header of 20 bits and a CRC of 16, and what the first 8 symbols hold already. */
    uint32_t bits = (8U * (uint32_t)len) + 44U;
    uint32_t block = 4U * (spreading - (lora_slow() ? 2U : 0U));
    uint32_t symbols = 8U;
    uint32_t quarters = 0U;

    bits = (bits > (4U * spreading)) ? (bits - (4U * spreading)) : 0U;
    symbols += ((bits + block - 1U) / block) * lora.priv.settings.coding;

    /* The preamble has 4.25 symbols more than one sets. */
    quarters = (4U * (LORA_PREAMBLE + symbols)) + 17U;

    return (((lora_symbol_us() * quarters) / 4U) + 999U) / 1000U;
}

/*****************************************************************************************************/
/**
 * @brief The time over which nodes that want to send at once spread out.
 *
 * @return The time in milliseconds.
 */
uint32_t lora_window_ms(void)
{
    return LORA_WINDOW_PLACES * (((LORA_PLACE_SYMBOLS * lora_symbol_us()) / 1000U) + LORA_PLACE_MS);
}

/*****************************************************************************************************/
/**
 * @brief Has that time come? It must not be more than 24 days away.
 *
 * @param[in] when  The time, on the scale of HAL_GetTick().
 * @return true if it is now or was before.
 */
bool lora_due(uint32_t when)
{
    return (HAL_GetTick() - when) < 0x80000000U;
}

/*****************************************************************************************************/
/**
 * @brief Put a message into the inbox.
 *
 * @param[in] about  Everything of it but the data.
 * @param[in] data   The about->len bytes of it.
 * @return false if there is no room.
 */
bool lora_deliver(const lora_message_t *about, const uint8_t *data)
{
    bool room = (lora.priv.inbox_count < LORA_INBOX);
    uint32_t place = (uint32_t)lora.priv.inbox_first + lora.priv.inbox_count;
    lora_message_t *message = &lora.priv.inbox[place % LORA_INBOX];

    if (room)
    {
        /* With data all 0, so there is one after the text. */
        *message = *about;
        memcpy(message->data, data, about->len);
        lora.priv.inbox_count++;
    }

    return room;
}

/*****************************************************************************************************/
/**
 * @brief The message that goes out has come to its end.
 *
 * @param[in] result  How.
 */
void lora_job_end(lora_err_t result)
{
    lora.priv.job.state  = LORA_JOB_NONE;
    lora.priv.job.result = result;

    /* Kept apart, so a lora_send() in another thread cannot write over it. */
    if (!lora.priv.job.waited)
    {
        lora.priv.result = result;
    }
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Set up the chip from nothing, and listen.
 *
 * @return LORA_ERR_NONE, or what the chip says.
 */
static lora_err_t lora_wake(void)
{
    lora_err_t err = lora_chip_start();

    if (err == LORA_ERR_NONE)
    {
        lora_antenna_cb(LORA_ANTENNA_RECEIVE);
        err = lora_chip_listen();
    }

    lora.priv.radio    = (err == LORA_ERR_NONE) ? LORA_RADIO_LISTEN : LORA_RADIO_LOST;
    lora.priv.fault    = err;
    lora.priv.start    = HAL_GetTick();
    lora.priv.looked   = lora.priv.start;
    lora.priv.incoming = false;

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Take other settings. A chip that sleeps gets them when it wakes.
 *
 * @param[in] settings  All of them.
 * @return LORA_ERR_NONE, LORA_ERR_INVALID, LORA_ERR_UNSUPPORTED, LORA_ERR_BUSY, or what the chip says.
 */
static lora_err_t lora_change_settings(const lora_settings_t *settings)
{
    const lora_settings_t old = lora.priv.settings;
    uint8_t code = 0U;
    lora_err_t err = LORA_ERR_NONE;

    if (!LORA_FREQUENCY_OK(settings->frequency) ||
        !LORA_POWER_OK(settings->frequency, settings->power) || (settings->spreading < 7U) ||
        (settings->spreading > 12U) || (settings->coding < 5U) || (settings->coding > 8U))
    {
        err = LORA_ERR_INVALID;
    }
    else if (lora_chip_bandwidth(settings->spreading, settings->bandwidth, &code) != LORA_ERR_NONE)
    {
        err = LORA_ERR_UNSUPPORTED;
    }
    else if (lora_is_sending())
    {
        err = LORA_ERR_BUSY;
    }
    else
    {
        lora.priv.settings = *settings;

        if (lora.priv.radio != LORA_RADIO_OFF)
        {
            err = lora_wake();
        }

        if (err == LORA_ERR_UNSUPPORTED)
        {
            /* The chip says that of itself, an SX1272 for one. Go on as before. */
            lora.priv.settings = old;
            (void)lora_wake();
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief What a range is, in this band.
 *
 * @param[in]  range     A LORA_RANGE_ value.
 * @param[out] settings  Its spreading factor and bandwidth go here.
 * @return LORA_ERR_NONE or LORA_ERR_INVALID.
 */
static lora_err_t lora_range_settings(uint8_t range, lora_settings_t *settings)
{
    bool high = LORA_HIGH_BAND(settings->frequency);
    lora_err_t err = LORA_ERR_NONE;

    switch (range)
    {
        case LORA_RANGE_FAST:
            settings->spreading = 7U;
            settings->bandwidth = high ? 812500U : 125000U;
            break;

        case LORA_RANGE_NORMAL:
            settings->spreading = high ? 10U : 9U;
            settings->bandwidth = high ? 406250U : 125000U;
            break;

        case LORA_RANGE_FAR:
            settings->spreading = 12U;
            settings->bandwidth = high ? 203125U : 125000U;
            break;

        default:
            err = LORA_ERR_INVALID;
            break;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Whether anything is on its way out, or waits for that.
 *
 * @return true if so.
 */
static bool lora_is_sending(void)
{
    bool sending = (lora.priv.job.state != LORA_JOB_NONE) || (lora.priv.radio == LORA_RADIO_CHECK) ||
                   (lora.priv.radio == LORA_RADIO_SEND);

#if (LORA_USE_NETWORK != 0)
    for (uint8_t i = 0U; i < LORA_OUTBOX; i++)
    {
        sending = sending || (lora.priv.outbox[i].len != 0U);
    }
#endif

    return sending;
}

/*****************************************************************************************************/
/**
 * @brief Check what lora_send() and lora_send_nb() are given.
 *
 * @param[in] to   The node.
 * @param[in] len  The bytes.
 * @return LORA_ERR_NONE, LORA_ERR_INVALID or LORA_ERR_KEY.
 */
static lora_err_t lora_can_send(uint8_t to, uint32_t len)
{
    lora_err_t err = LORA_ERR_NONE;

    if ((!lora.priv.ready) || (len > LORA_DATA_MAX))
    {
        err = LORA_ERR_INVALID;
    }
#if (LORA_USE_NETWORK != 0)
    else if (to == lora.priv.node)
#else
    else if (len == 0U)
#endif
    {
        err = LORA_ERR_INVALID;
    }
#if (LORA_USE_KEY != 0)
    else if (!lora.priv.has_key)
    {
        err = LORA_ERR_KEY;
    }
#endif
    else
    {
        /* All is well. */
    }

    (void)to;

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Take over a message to send.
 *
 * @param[in] to      The node.
 * @param[in] data    The bytes.
 * @param[in] len     How many.
 * @param[in] waited  true from lora_send(), which waits for it.
 * @return LORA_ERR_NONE, LORA_ERR_BUSY, LORA_ERR_MUTEX, or what the chip says.
 */
static lora_err_t lora_begin(uint8_t to, const void *data, uint8_t len, bool waited)
{
    lora_job_t *job = &lora.priv.job;
    lora_err_t err = LORA_ERR_MUTEX;

    if (osal_mutex_lock(&lora.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = (job->state != LORA_JOB_NONE) ? LORA_ERR_BUSY : LORA_ERR_NONE;

        if ((err == LORA_ERR_NONE) &&
            ((lora.priv.radio == LORA_RADIO_OFF) || (lora.priv.radio == LORA_RADIO_LOST)))
        {
            err = lora_wake();
        }

        if (err == LORA_ERR_NONE)
        {
            if (len != 0U)
            {
                memcpy(job->data, data, len);
            }

            job->id++;
            job->to       = to;
            job->len      = len;
            job->waited   = waited;
            job->tries    = 0U;
            job->attempt  = 0U;
            job->renewals = 0U;
            job->due      = HAL_GetTick();
            job->state    = LORA_JOB_READY;
            lora_step();
        }

        osal_mutex_unlock(&lora.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Move the radio one step, and say how the message of the caller's kind goes.
 *
 * @param[in] waited  true from lora_send(), for its own message.
 * @return LORA_ERR_BUSY while it is on its way, then how it ended.
 */
static lora_err_t lora_advance(bool waited)
{
    lora_err_t err = LORA_ERR_MUTEX;

    if (!lora.priv.ready)
    {
        err = LORA_ERR_INVALID;
    }
    else if (osal_mutex_lock(&lora.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        lora_step();

        /* A message of the other kind is no news to this caller. */
        if ((lora.priv.job.state != LORA_JOB_NONE) && (lora.priv.job.waited == waited))
        {
            err = LORA_ERR_BUSY;
        }
        else if (waited)
        {
            err = lora.priv.job.result;
        }
        else
        {
            err = (lora.priv.radio == LORA_RADIO_LOST) ? lora.priv.fault : lora.priv.result;
        }

        osal_mutex_unlock(&lora.priv.mutex);
    }
    else
    {
        /* It stays at LORA_ERR_MUTEX. */
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Move the radio one step, and look into the inbox once.
 *
 * @param[out] message  The oldest message, if there is one.
 * @return LORA_ERR_NONE, LORA_ERR_TIMEOUT if there is none, LORA_ERR_KEY or LORA_ERR_MUTEX.
 */
static lora_err_t lora_take(lora_message_t *message)
{
    lora_err_t err = LORA_ERR_MUTEX;

    if (osal_mutex_lock(&lora.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        if (lora.priv.radio == LORA_RADIO_OFF)
        {
            (void)lora_wake();
        }

        lora_step();
        err = LORA_ERR_TIMEOUT;

#if (LORA_USE_KEY != 0)
        if (!lora.priv.has_key)
        {
            err = LORA_ERR_KEY;
        }
#endif

        if (lora.priv.inbox_count != 0U)
        {
            *message = lora.priv.inbox[lora.priv.inbox_first];
            lora.priv.inbox_first = (uint8_t)((lora.priv.inbox_first + 1U) % LORA_INBOX);
            lora.priv.inbox_count--;
            err = LORA_ERR_NONE;
        }

        osal_mutex_unlock(&lora.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Do what there is to do now. It never waits for the air. The mutex must be held.
 */
static void lora_step(void)
{
    uint8_t events = 0U;
    lora_err_t err = LORA_ERR_NONE;

    if (lora.priv.radio == LORA_RADIO_LOST)
    {
        if (lora_due(lora.priv.start + LORA_RETRY_MS))
        {
            (void)lora_wake();
        }
    }
    else if (lora.priv.radio != LORA_RADIO_OFF)
    {
        err = lora_chip_poll(&events);

        if ((err == LORA_ERR_NONE) && ((events & LORA_EVENT_NEVER) == LORA_EVENT_NEVER))
        {
            err = LORA_ERR_NO_DEVICE;
        }

        if (err != LORA_ERR_NONE)
        {
            lora_restart(err);
        }
        else if (lora.priv.radio == LORA_RADIO_LISTEN)
        {
            lora_listening(events);
        }
        else if (lora.priv.radio == LORA_RADIO_CHECK)
        {
            lora_checking(events);
        }
        else
        {
            lora_sending(events);
        }
    }
    else
    {
        /* It sleeps. */
    }
}

/*****************************************************************************************************/
/**
 * @brief The step while the radio listens.
 *
 * @param[in] events  What happened since the last one.
 */
static void lora_listening(uint8_t events)
{
    lora_job_t *job = &lora.priv.job;
    bool listens = true;
    lora_err_t err = LORA_ERR_NONE;

    /* Looking at the air now would lose the packet. If it was only noise, no header follows. */
    if (((events & LORA_EVENT_PREAMBLE) != 0U) && !lora.priv.incoming)
    {
        lora.priv.incoming       = true;
        lora.priv.incoming_start = HAL_GetTick();
        lora.priv.incoming_ms    = 1U + ((LORA_START_SYMBOLS * lora_symbol_us()) / 1000U);
    }

    if ((events & LORA_EVENT_INCOMING) != 0U)
    {
        lora.priv.incoming       = true;
        lora.priv.incoming_start = HAL_GetTick();
        lora.priv.incoming_ms    = lora_packet_ms(255U);
    }

    if ((events & (LORA_EVENT_RECEIVED | LORA_EVENT_BROKEN)) != 0U)
    {
        /* All who waited for the end of it would begin now, at the same moment. */
        lora.priv.incoming = false;
        lora.priv.hold     = HAL_GetTick();
        lora.priv.hold_ms  = lora_random(lora_window_ms());
    }

    if ((events & LORA_EVENT_RECEIVED) != 0U)
    {
        /* So it is known now who took the air. */
        lora.priv.taken = 0U;
        err = lora_fetch();
    }

    /* A packet that faded away in the middle has no end. */
    if (lora.priv.incoming && lora_due(lora.priv.incoming_start + lora.priv.incoming_ms))
    {
        lora.priv.incoming = false;
    }

    /* A chip whose supply was gone for a moment is as after its reset, and hears nothing. */
    if ((err == LORA_ERR_NONE) && lora_due(lora.priv.looked + LORA_LOOK_MS))
    {
        lora.priv.looked = HAL_GetTick();
        err = lora_chip_listening(&listens);
        err = ((err == LORA_ERR_NONE) && !listens) ? LORA_ERR_DEVICE : err;
    }

    /* Somebody else sends without end. */
    if ((job->state == LORA_JOB_READY) &&
        lora_due(job->due + (LORA_PATIENCE * lora_packet_ms(255U))))
    {
        lora_job_end(LORA_ERR_TIMEOUT);
    }

    if (err != LORA_ERR_NONE)
    {
        lora_restart(err);
    }
    else if (!lora.priv.incoming)
    {
        if ((job->state == LORA_JOB_ANSWER) && lora_due(job->due))
        {
            lora_job_again(LORA_ERR_NO_ANSWER);
        }

        lora_next();
    }
    else
    {
        /* Sending now would break the packet that comes in. */
    }
}

/*****************************************************************************************************/
/**
 * @brief The step while the radio looks whether somebody else is sending.
 *
 * @param[in] events  What happened since the last one.
 */
static void lora_checking(uint8_t events)
{
    if ((events & LORA_EVENT_CHECKED) != 0U)
    {
        if (((events & LORA_EVENT_TAKEN) != 0U) && (lora.priv.taken < LORA_TAKEN_MAX))
        {
            /* Hear that one out, it may be for this node. */
            lora.priv.taken++;
            lora.priv.hold    = HAL_GetTick();
            lora.priv.hold_ms = lora_random(lora_window_ms());
            lora_listen_again();
        }
#if (LORA_USE_NETWORK != 0)
        else if (((events & LORA_EVENT_TAKEN) == 0U) && (lora.priv.taken != 0U) &&
                 ((lora.priv.turn == LORA_TURN_JOB) || !lora.priv.outbox[lora.priv.turn].urgent))
        {
            /* This node did not hear what it was. It may have been a message, so its answer comes. */
            lora.priv.taken   = 0U;
            lora.priv.hold    = HAL_GetTick();
            lora.priv.hold_ms = lora_net_quiet_ms() + lora_random(lora_window_ms());
            lora_listen_again();
        }
#endif
        else
        {
            lora_transmit();
        }
    }
    else if (lora_due(lora.priv.start + lora.priv.limit))
    {
        lora_restart(LORA_ERR_DEVICE);
    }
    else
    {
        /* Not yet. */
    }
}

/*****************************************************************************************************/
/**
 * @brief The step while a packet goes out.
 *
 * @param[in] events  What happened since the last one.
 */
static void lora_sending(uint8_t events)
{
    if ((events & LORA_EVENT_SENT) != 0U)
    {
#if (LORA_USE_NETWORK != 0)
        if (lora.priv.turn != LORA_TURN_JOB)
        {
            lora.priv.outbox[lora.priv.turn].len = 0U;
#if (LORA_USE_KEY != 0)
            if ((lora.priv.outbox[lora.priv.turn].frame[LORA_AT_FLAGS] & LORA_FLAG_TYPE) ==
                LORA_FLAG_HELLO)
            {
                /* The message comes again right now. */
                lora.priv.hold    = HAL_GetTick();
                lora.priv.hold_ms = lora_net_quiet_ms();
            }
#endif
        }
        else if (lora.priv.job.to != LORA_ALL)
        {
            lora.priv.job.state = LORA_JOB_ANSWER;
            lora.priv.job.due   = HAL_GetTick() + lora_net_answer_ms();
        }
        else
#endif
        {
            lora_job_end(LORA_ERR_NONE);
        }

        lora_listen_again();
    }
    else if (lora_due(lora.priv.start + lora.priv.limit))
    {
        lora_restart(LORA_ERR_DEVICE);
    }
    else
    {
        /* Not yet. */
    }
}

/*****************************************************************************************************/
/**
 * @brief Take the packet out of the chip, and do what it asks for.
 *
 * @return LORA_ERR_NONE, or what the chip says.
 */
static lora_err_t lora_fetch(void)
{
    uint8_t len = 0U;
    int16_t rssi = 0;
    int8_t snr = 0;
    lora_err_t err = lora_chip_read(lora.priv.frame, &len, &rssi, &snr);

    if ((err == LORA_ERR_NONE) && (len != 0U))
    {
#if (LORA_USE_NETWORK != 0)
        lora_net_in(len, rssi, snr);
#else
        lora_message_t about = { rssi, snr, LORA_ALL, LORA_ALL, 0U, len, { 0U } };

        lora.data.rssi = rssi;
        lora.data.snr  = snr;
        (void)lora_deliver(&about, lora.priv.frame);
#endif
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief If a packet may go out now, look whether the air is free for it.
 */
static void lora_next(void)
{
    uint8_t turn = LORA_TURN_NONE;
#if (LORA_USE_NETWORK != 0)
    const lora_packet_t *packet = NULL;
    uint32_t waited = 0U;
    uint32_t most = 0U;
#endif
    lora_err_t err = LORA_ERR_NONE;

    if ((HAL_GetTick() - lora.priv.hold) >= lora.priv.hold_ms)
    {
        if ((lora.priv.job.state == LORA_JOB_READY) && lora_due(lora.priv.job.due))
        {
            turn = LORA_TURN_JOB;
        }

#if (LORA_USE_NETWORK != 0)
        /* The others wait for these, so they go before the message of this node: answers first,
           then what has waited the longest. */
        for (uint8_t i = 0U; i < LORA_OUTBOX; i++)
        {
            packet = &lora.priv.outbox[i];
            waited = (HAL_GetTick() - packet->since) | (packet->urgent ? 0x80000000U : 0U);

            if ((packet->len != 0U) && (waited >= most))
            {
                most = waited;
                turn = i;
            }
        }
#endif
    }

    if (turn != LORA_TURN_NONE)
    {
        lora.priv.turn  = turn;
        lora.priv.radio = LORA_RADIO_CHECK;
        lora.priv.start = HAL_GetTick();
        lora.priv.limit = (lora_window_ms() / LORA_WINDOW_PLACES) + LORA_LATE_MS;
        err = lora_chip_check();

        if (err != LORA_ERR_NONE)
        {
            lora_restart(err);
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Send the packet whose turn it is.
 */
static void lora_transmit(void)
{
    const uint8_t *frame = lora.priv.frame;
    uint8_t len = 0U;
    uint32_t air_ms = 0U;
    lora_err_t err = LORA_ERR_NONE;

#if (LORA_USE_NETWORK != 0)
    if (lora.priv.turn != LORA_TURN_JOB)
    {
        frame = lora.priv.outbox[lora.priv.turn].frame;
        len   = lora.priv.outbox[lora.priv.turn].len;
    }
    else
    {
        len = lora_net_frame();
    }
#else
    frame = lora.priv.job.data;
    len   = lora.priv.job.len;
#endif

    lora_antenna_cb(LORA_ANTENNA_SEND);
    err    = lora_chip_send(frame, len);
    air_ms = lora_packet_ms(len);

    lora.data.air_ms += air_ms;
    lora.priv.taken = 0U;
    lora.priv.radio = LORA_RADIO_SEND;
    lora.priv.start = HAL_GetTick();
    lora.priv.limit = air_ms + LORA_LATE_MS;

    if (err != LORA_ERR_NONE)
    {
        lora_restart(err);
    }
}

/*****************************************************************************************************/
/**
 * @brief Go back to listening.
 */
static void lora_listen_again(void)
{
    lora_err_t err = LORA_ERR_NONE;

    lora_antenna_cb(LORA_ANTENNA_RECEIVE);
    err = lora_chip_listen();

    lora.priv.radio    = LORA_RADIO_LISTEN;
    lora.priv.looked   = HAL_GetTick();
    lora.priv.incoming = false;

    if (err != LORA_ERR_NONE)
    {
        lora_restart(err);
    }
}

/*****************************************************************************************************/
/**
 * @brief The chip did not do what it should. Begin again with it.
 *
 * @param[in] reason  What went wrong.
 */
static void lora_restart(lora_err_t reason)
{
    bool sending = (lora.priv.radio == LORA_RADIO_CHECK) || (lora.priv.radio == LORA_RADIO_SEND);
    lora_err_t err = LORA_ERR_NONE;

#if (LORA_USE_NETWORK != 0)
    if (sending && (lora.priv.turn != LORA_TURN_JOB))
    {
        /* Whoever wanted this packet asks again. */
        lora.priv.outbox[lora.priv.turn].len = 0U;
        sending = false;
    }
#endif

    err = lora_wake();

    if (lora.priv.job.state == LORA_JOB_NONE)
    {
        /* Nobody waits for anything. */
    }
    else if (err != LORA_ERR_NONE)
    {
        lora_job_end(err);
    }
    else if (sending)
    {
        lora_job_again(reason);
    }
    else
    {
        /* The answer can still come. */
    }
}

/*****************************************************************************************************/
/**
 * @brief That try was for nothing. Take another one, or give up.
 *
 * @param[in] reason  Why it was.
 */
static void lora_job_again(lora_err_t reason)
{
    lora_job_t *job = &lora.priv.job;

    job->tries++;

    if (job->tries >= LORA_TRIES)
    {
        lora_job_end(reason);
    }
    else
    {
        /* Two nodes that sent at the same moment do so again, if both wait the same time. */
        job->state = LORA_JOB_READY;
        job->due   = HAL_GetTick() + lora_random(lora_window_ms());
    }
}

/*****************************************************************************************************/
/**
 * @brief How long one symbol is.
 *
 * @return The time in microseconds.
 */
static uint32_t lora_symbol_us(void)
{
    return (1000000U << lora.priv.settings.spreading) / lora.priv.settings.bandwidth;
}
