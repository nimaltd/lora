/**
 * @file        lora_sx128x.c
 * @brief       SX1280 and SX1281, for 2.4 GHz.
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

#if (LORA_CHIP == LORA_CHIP_SX128X)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define LORA_CMD_GET_IRQ        0x15U
#define LORA_CMD_GET_PACKET     0x17U
#define LORA_CMD_WRITE_REG      0x18U
#define LORA_CMD_READ_REG       0x19U
#define LORA_CMD_WRITE_BUFFER   0x1AU
#define LORA_CMD_READ_BUFFER    0x1BU
#define LORA_CMD_GET_STRENGTH   0x1DU
#define LORA_CMD_GET_RSSI       0x1FU
#define LORA_CMD_STANDBY        0x80U
#define LORA_CMD_RECEIVE        0x82U
#define LORA_CMD_SEND           0x83U
#define LORA_CMD_SLEEP          0x84U
#define LORA_CMD_FREQUENCY      0x86U
#define LORA_CMD_CHECK_PARAMS   0x88U
#define LORA_CMD_PACKET_TYPE    0x8AU
#define LORA_CMD_MODEM          0x8BU
#define LORA_CMD_PACKET_PARAMS  0x8CU
#define LORA_CMD_SET_IRQ        0x8DU
#define LORA_CMD_POWER          0x8EU
#define LORA_CMD_BUFFER_BASE    0x8FU
#define LORA_CMD_REGULATOR      0x96U
#define LORA_CMD_CLEAR_IRQ      0x97U
#define LORA_CMD_GET_STATUS     0xC0U
#define LORA_CMD_CHECK          0xC5U

#define LORA_REG_GAIN           0x0891U
#define LORA_REG_SPREADING      0x0925U
#define LORA_REG_CORRECTION     0x093CU
#define LORA_REG_SYNC_WORD      0x0944U

#define LORA_IRQ_SENT           0x0001U
#define LORA_IRQ_RECEIVED       0x0002U
#define LORA_IRQ_HEADER         0x0010U
#define LORA_IRQ_HEADER_BAD     0x0020U
#define LORA_IRQ_CRC            0x0040U
#define LORA_IRQ_CHECKED        0x1000U
#define LORA_IRQ_TAKEN          0x2000U
#define LORA_IRQ_PREAMBLE       0x8000U
#define LORA_IRQ_ALL            0xB073U

#define LORA_STATUS_MODE        0xE0U   /* In the status: what the chip does. */
#define LORA_STATUS_RECEIVES    0xA0U

/* The least power, which the chip counts from. */
#define LORA_POWER_LEAST        (-18)

/*
 * ****************************************************************************************************
 * Constants
 * ****************************************************************************************************
*/

static const lora_bandwidth_t lora_bandwidths[] =
{
    { 203125U,  0x34U },
    { 406250U,  0x26U },
    { 812500U,  0x18U },
    { 1625000U, 0x0AU },
    { 0U,       0U },
};

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static void lora_command(uint8_t command, const uint8_t *data, uint8_t len);
static void lora_ask(uint8_t command, uint8_t *answer, uint8_t len);
static void lora_put(uint16_t address, const uint8_t *data, uint8_t len);
static void lora_get(uint16_t address, uint8_t *data, uint8_t len);
static void lora_change(uint16_t address, uint8_t set);
static void lora_standby(void);
static void lora_packet(uint8_t len);
static void lora_set_modulation(void);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Set up the chip from nothing, as lora.priv.settings says. It is in standby then.
 *
 * @return LORA_ERR_NONE, LORA_ERR_NO_DEVICE or LORA_ERR_SPI.
 */
lora_err_t lora_chip_start(void)
{
    const lora_settings_t *settings = &lora.priv.settings;
    /* The chip counts in steps of 52 MHz / 2^18, which is 198 Hz. */
    uint32_t steps = (uint32_t)(((uint64_t)settings->frequency << 18) / 52000000U);
    const uint8_t frequency[] = { LORA_BYTE(steps, 2U), LORA_BYTE(steps, 1U), LORA_BYTE(steps, 0U) };
    /* Each half of the word goes to the upper half of a byte. */
    const uint8_t sync_word[] = { (uint8_t)((settings->sync_word & 0xF0U) | 0x04U),
                                  (uint8_t)((settings->sync_word << 4) | 0x04U) };
    const uint8_t regulator[] = { LORA_DCDC };
    const uint8_t type[] = { 1U };
    const uint8_t zeros[] = { 0U, 0U };
    /* With 20 us to rise and to fall. */
    const uint8_t power[] = { (uint8_t)(settings->power - LORA_POWER_LEAST), 0xE0U };
    /* Four symbols. */
    const uint8_t check[] = { 0x40U };
    const uint8_t irq[] = { LORA_BYTE(LORA_IRQ_ALL, 1U), LORA_BYTE(LORA_IRQ_ALL, 0U),
                            0U, LORA_IRQ_RECEIVED, 0U, 0U, 0U, 0U };
    uint8_t echo[] = { 0U, 0U };
    lora_err_t err = LORA_ERR_NONE;

    lora_bus_reset();
    lora_standby();
    lora_command(LORA_CMD_PACKET_TYPE, type, 1U);

    /* A chip that keeps what is written to it is one. */
    lora_put(LORA_REG_SYNC_WORD, sync_word, 2U);
    lora_get(LORA_REG_SYNC_WORD, echo, 2U);
    err = lora_bus_result();

    if ((err == LORA_ERR_NONE) && ((echo[0] != sync_word[0]) || (echo[1] != sync_word[1])))
    {
        err = LORA_ERR_NO_DEVICE;
    }

    if (err == LORA_ERR_NONE)
    {
        lora_command(LORA_CMD_REGULATOR, regulator, 1U);
        lora_command(LORA_CMD_FREQUENCY, frequency, 3U);
        lora_command(LORA_CMD_BUFFER_BASE, zeros, 2U);
        lora_set_modulation();
        lora_command(LORA_CMD_POWER, power, 2U);
        lora_command(LORA_CMD_CHECK_PARAMS, check, 1U);

        /* Receive 3 dB better, for 0.7 mA more. */
        lora_change(LORA_REG_GAIN, 0xC0U);

        /* DIO1 goes high for a packet that came in. It may wake the STM32 from its sleep. */
        lora_command(LORA_CMD_SET_IRQ, irq, 8U);

        err = lora_bus_result();
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief The chip's code of a bandwidth.
 *
 * @param[in]  spreading  The spreading factor. All go with all bandwidths here.
 * @param[in]  bandwidth  In Hz.
 * @param[out] code       The code.
 * @return LORA_ERR_NONE, or LORA_ERR_UNSUPPORTED.
 */
lora_err_t lora_chip_bandwidth(uint8_t spreading, uint32_t bandwidth, uint8_t *code)
{
    const lora_bandwidth_t *entry = lora_bandwidths;

    (void)spreading;

    while ((entry->hz != 0U) && (entry->hz != bandwidth))
    {
        entry++;
    }

    *code = entry->code;

    return (entry->hz != 0U) ? LORA_ERR_NONE : LORA_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief Listen, until told otherwise.
 *
 * @return LORA_ERR_NONE or LORA_ERR_SPI.
 */
lora_err_t lora_chip_listen(void)
{
    const uint8_t forever[] = { 0x02U, 0xFFU, 0xFFU };
    const uint8_t flags[] = { 0xFFU, 0xFFU };

    lora_standby();
    lora_packet(255U);
    lora_command(LORA_CMD_CLEAR_IRQ, flags, 2U);
    lora_command(LORA_CMD_RECEIVE, forever, 3U);

    return lora_bus_result();
}

/*****************************************************************************************************/
/**
 * @brief Look whether somebody is sending.
 *
 * @return LORA_ERR_NONE or LORA_ERR_SPI.
 */
lora_err_t lora_chip_check(void)
{
    const uint8_t flags[] = { 0xFFU, 0xFFU };

    lora_standby();
    lora_command(LORA_CMD_CLEAR_IRQ, flags, 2U);
    lora_command(LORA_CMD_CHECK, flags, 0U);

    return lora_bus_result();
}

/*****************************************************************************************************/
/**
 * @brief Send a packet.
 *
 * @param[in] frame  Its bytes.
 * @param[in] len    How many, 1 at least.
 * @return LORA_ERR_NONE or LORA_ERR_SPI.
 */
lora_err_t lora_chip_send(const uint8_t *frame, uint8_t len)
{
    const uint8_t head[] = { LORA_CMD_WRITE_BUFFER, 0U };
    const uint8_t no_timeout[] = { 0U, 0U, 0U };
    const uint8_t flags[] = { 0xFFU, 0xFFU };

    lora_standby();
    lora_bus_send(head, 2U, frame, len);
    lora_packet(len);
    lora_command(LORA_CMD_CLEAR_IRQ, flags, 2U);
    lora_command(LORA_CMD_SEND, no_timeout, 3U);

    return lora_bus_result();
}

/*****************************************************************************************************/
/**
 * @brief Ask what happened since the last time.
 *
 * @param[out] events  LORA_EVENT_ bits.
 * @return LORA_ERR_NONE or LORA_ERR_SPI.
 */
lora_err_t lora_chip_poll(uint8_t *events)
{
    uint8_t flags[] = { 0U, 0U };
    uint16_t irq = 0U;

    lora_ask(LORA_CMD_GET_IRQ, flags, 2U);
    irq = (uint16_t)((uint16_t)((uint16_t)flags[0] << 8) | flags[1]);

    *events = 0U;

    if (irq != 0U)
    {
        /* Only those that were seen, not one that came meanwhile. */
        lora_command(LORA_CMD_CLEAR_IRQ, flags, 2U);

        *events |= ((irq & LORA_IRQ_SENT) != 0U) ? LORA_EVENT_SENT : 0U;
        *events |= ((irq & LORA_IRQ_PREAMBLE) != 0U) ? LORA_EVENT_PREAMBLE : 0U;
        *events |= ((irq & LORA_IRQ_HEADER) != 0U) ? LORA_EVENT_INCOMING : 0U;
        *events |= ((irq & LORA_IRQ_CHECKED) != 0U) ? LORA_EVENT_CHECKED : 0U;
        *events |= ((irq & LORA_IRQ_TAKEN) != 0U) ? LORA_EVENT_TAKEN : 0U;

        if ((irq & (LORA_IRQ_CRC | LORA_IRQ_HEADER_BAD)) != 0U)
        {
            *events |= LORA_EVENT_BROKEN;
        }
        else
        {
            *events |= ((irq & LORA_IRQ_RECEIVED) != 0U) ? LORA_EVENT_RECEIVED : 0U;
        }
    }

    return lora_bus_result();
}

/*****************************************************************************************************/
/**
 * @brief Take the packet that came in.
 *
 * @param[out] frame  Its bytes, LORA_FRAME_MAX at most.
 * @param[out] len    How many. 0: it is longer than that, and was left out.
 * @param[out] rssi   How strong it was, in dBm.
 * @param[out] snr    How far above the noise, in dB.
 * @return LORA_ERR_NONE or LORA_ERR_SPI.
 */
lora_err_t lora_chip_read(uint8_t *frame, uint8_t *len, int16_t *rssi, int8_t *snr)
{
    uint8_t packet[] = { 0U, 0U };
    uint8_t strength[] = { 0U, 0U };
    uint32_t size = 0U;

    lora_ask(LORA_CMD_GET_PACKET, packet, 2U);
    lora_ask(LORA_CMD_GET_STRENGTH, strength, 2U);

    size = packet[0];
    *len = 0U;

    if (size <= LORA_FRAME_MAX)
    {
        const uint8_t head[] = { LORA_CMD_READ_BUFFER, packet[1], 0U };

        lora_bus_get(head, 3U, frame, packet[0]);
        *len = packet[0];
    }

    /* Below the noise the chip shows the noise, not the packet. */
    *snr = (int8_t)((int8_t)strength[1] / 4);
    *rssi = (int16_t)(-(int16_t)(strength[0] / 2U) + ((*snr < 0) ? *snr : 0));

    return lora_bus_result();
}

/*****************************************************************************************************/
/**
 * @brief Ask whether the chip still listens.
 *
 * @param[out] yes  true if it does.
 * @return LORA_ERR_NONE or LORA_ERR_SPI.
 */
lora_err_t lora_chip_listening(bool *yes)
{
    const uint8_t head = LORA_CMD_GET_STATUS;
    uint8_t status = 0U;

    lora_bus_get(&head, 1U, &status, 1U);
    *yes = ((status & LORA_STATUS_MODE) == LORA_STATUS_RECEIVES);

    return lora_bus_result();
}

/*****************************************************************************************************/
/**
 * @brief Put the chip to sleep, at 0.2 uA. It forgets all.
 *
 * @return LORA_ERR_NONE or LORA_ERR_SPI.
 */
lora_err_t lora_chip_sleep(void)
{
    const uint8_t cold[] = { 0U };

    lora_standby();
    lora_command(LORA_CMD_SLEEP, cold, 1U);

    return lora_bus_result();
}

/*****************************************************************************************************/
/**
 * @brief A number from the noise of the receiver. The chip listens before and after it.
 *
 * @param[out] noise  32 bits of it.
 * @return LORA_ERR_NONE or LORA_ERR_SPI.
 */
lora_err_t lora_chip_noise(uint32_t *noise)
{
    uint8_t strength = 0U;

    *noise = 0U;

    /* This chip has no random numbers, but the strength of the noise moves with each look. */
    for (uint8_t look = 0U; look < 32U; look++)
    {
        osal_delay_ms(1U);
        lora_ask(LORA_CMD_GET_RSSI, &strength, 1U);
        *noise = (*noise * 33U) ^ strength;
    }

    return lora_bus_result();
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Send a command.
 *
 * @param[in] command  Which one.
 * @param[in] data     What belongs to it, or anything if that is nothing.
 * @param[in] len      Its bytes.
 */
static void lora_command(uint8_t command, const uint8_t *data, uint8_t len)
{
    lora_bus_send(&command, 1U, data, len);
}

/*****************************************************************************************************/
/**
 * @brief Send a command that has an answer.
 *
 * @param[in]  command  Which one.
 * @param[out] answer   The answer.
 * @param[in]  len      Its bytes.
 */
static void lora_ask(uint8_t command, uint8_t *answer, uint8_t len)
{
    /* The chip's status comes before it. */
    const uint8_t head[] = { command, 0U };

    lora_bus_get(head, 2U, answer, len);
}

/*****************************************************************************************************/
/**
 * @brief Write registers.
 *
 * @param[in] address  The first one.
 * @param[in] data     What.
 * @param[in] len      How many.
 */
static void lora_put(uint16_t address, const uint8_t *data, uint8_t len)
{
    const uint8_t head[] = { LORA_CMD_WRITE_REG, LORA_BYTE(address, 1U), LORA_BYTE(address, 0U) };

    lora_bus_send(head, 3U, data, len);
}

/*****************************************************************************************************/
/**
 * @brief Read registers.
 *
 * @param[in]  address  The first one.
 * @param[out] data     What they hold.
 * @param[in]  len      How many.
 */
static void lora_get(uint16_t address, uint8_t *data, uint8_t len)
{
    const uint8_t head[] = { LORA_CMD_READ_REG, LORA_BYTE(address, 1U), LORA_BYTE(address, 0U), 0U };

    lora_bus_get(head, 4U, data, len);
}

/*****************************************************************************************************/
/**
 * @brief Set some bits of a register.
 *
 * @param[in] address  Which one.
 * @param[in] set      The bits to set.
 */
static void lora_change(uint16_t address, uint8_t set)
{
    uint8_t value = 0U;

    lora_get(address, &value, 1U);
    value |= set;
    lora_put(address, &value, 1U);
}

/*****************************************************************************************************/
/**
 * @brief End whatever the chip does.
 */
static void lora_standby(void)
{
    const uint8_t rc[] = { 0U };

    lora_command(LORA_CMD_STANDBY, rc, 1U);
}

/*****************************************************************************************************/
/**
 * @brief Set what a packet looks like: with a header, a CRC, and normal IQ.
 *
 * @param[in] len  Its bytes, or the most that may come in.
 */
static void lora_packet(uint8_t len)
{
    const uint8_t params[] = { 0x10U | (LORA_PREAMBLE / 2U), 0U, len, 0x20U, 0x40U, 0U, 0U };

    lora_command(LORA_CMD_PACKET_PARAMS, params, 7U);
}

/*****************************************************************************************************/
/**
 * @brief Set spreading factor, bandwidth and coding rate.
 */
static void lora_set_modulation(void)
{
    const lora_settings_t *settings = &lora.priv.settings;
    uint8_t modem[] = { (uint8_t)(settings->spreading << 4), 0U, (uint8_t)(settings->coding - 4U) };
    /* The datasheet wants this after each change of the spreading factor. */
    const uint8_t fit[] = { (settings->spreading < 9U) ? 0x37U : 0x32U };

    (void)lora_chip_bandwidth(settings->spreading, settings->bandwidth, &modem[1]);
    lora_command(LORA_CMD_MODEM, modem, 3U);
    lora_put(LORA_REG_SPREADING, fit, 1U);
    lora_change(LORA_REG_CORRECTION, 0x01U);
}

#endif /* LORA_CHIP */
