/**
 * @file        lora_sx126x.c
 * @brief       SX1261, SX1262, SX1268 and LLCC68.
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

#if (LORA_CHIP == LORA_CHIP_SX126X) || (LORA_CHIP == LORA_CHIP_LLCC68)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define LORA_CMD_CLEAR_IRQ      0x02U
#define LORA_CMD_CLEAR_ERRORS   0x07U
#define LORA_CMD_SET_IRQ        0x08U
#define LORA_CMD_WRITE_REG      0x0DU
#define LORA_CMD_WRITE_BUFFER   0x0EU
#define LORA_CMD_GET_IRQ        0x12U
#define LORA_CMD_GET_PACKET     0x13U
#define LORA_CMD_GET_STRENGTH   0x14U
#define LORA_CMD_GET_ERRORS     0x17U
#define LORA_CMD_READ_REG       0x1DU
#define LORA_CMD_READ_BUFFER    0x1EU
#define LORA_CMD_STANDBY        0x80U
#define LORA_CMD_RECEIVE        0x82U
#define LORA_CMD_SEND           0x83U
#define LORA_CMD_SLEEP          0x84U
#define LORA_CMD_FREQUENCY      0x86U
#define LORA_CMD_CHECK_PARAMS   0x88U
#define LORA_CMD_CALIBRATE      0x89U
#define LORA_CMD_PACKET_TYPE    0x8AU
#define LORA_CMD_MODEM          0x8BU
#define LORA_CMD_PACKET_PARAMS  0x8CU
#define LORA_CMD_POWER          0x8EU
#define LORA_CMD_BUFFER_BASE    0x8FU
#define LORA_CMD_PA             0x95U
#define LORA_CMD_REGULATOR      0x96U
#define LORA_CMD_TCXO           0x97U
#define LORA_CMD_IMAGE          0x98U
#define LORA_CMD_DIO2_SWITCH    0x9DU
#define LORA_CMD_GET_STATUS     0xC0U
#define LORA_CMD_CHECK          0xC5U

#define LORA_REG_INVERT         0x0736U
#define LORA_REG_SYNC_WORD      0x0740U
#define LORA_REG_NOISE          0x0819U
#define LORA_REG_MODULATION     0x0889U
#define LORA_REG_GAIN           0x08ACU
#define LORA_REG_CLAMP          0x08D8U
#define LORA_REG_ANALOG_LNA     0x08E2U
#define LORA_REG_ANALOG_MIXER   0x08E5U

#define LORA_IRQ_SENT           0x0001U
#define LORA_IRQ_RECEIVED       0x0002U
#define LORA_IRQ_PREAMBLE       0x0004U
#define LORA_IRQ_HEADER         0x0010U
#define LORA_IRQ_HEADER_BAD     0x0020U
#define LORA_IRQ_CRC            0x0040U
#define LORA_IRQ_CHECKED        0x0080U
#define LORA_IRQ_TAKEN          0x0100U
#define LORA_IRQ_ALL            0x01F7U

#define LORA_ERROR_CRYSTAL      0x20U   /* In the error bits: the 32 MHz did not start.  */
#define LORA_STATUS_MODE        0x70U   /* In the status: what the chip does.            */
#define LORA_STATUS_RECEIVES    0x50U

/*
 * ****************************************************************************************************
 * Constants
 * ****************************************************************************************************
*/

static const lora_bandwidth_t lora_bandwidths[] =
{
#if (LORA_CHIP != LORA_CHIP_LLCC68)
    { 62500U,  3U },
#endif
    { 125000U, 4U },
    { 250000U, 5U },
    { 500000U, 6U },
    { 0U,      0U },
};

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static void    lora_command(uint8_t command, const uint8_t *data, uint8_t len);
static void    lora_ask(uint8_t command, uint8_t *answer, uint8_t len);
static void    lora_put(uint16_t address, const uint8_t *data, uint8_t len);
static void    lora_get(uint16_t address, uint8_t *data, uint8_t len);
static void    lora_change(uint16_t address, uint8_t clear, uint8_t set);
static void    lora_standby(void);
static void    lora_packet(uint8_t len);
static void    lora_set_output(void);
static void    lora_set_modulation(void);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Set up the chip from nothing, as lora.priv.settings says. It is in standby then.
 *
 * @return LORA_ERR_NONE, LORA_ERR_NO_DEVICE, LORA_ERR_CRYSTAL or LORA_ERR_SPI.
 */
lora_err_t lora_chip_start(void)
{
    const lora_settings_t *settings = &lora.priv.settings;
    /* The chip counts in steps of 32 MHz / 2^25, which is 0.95 Hz. */
    uint32_t steps = (uint32_t)(((uint64_t)settings->frequency << 25) / 32000000U);
    const uint8_t frequency[] = { LORA_BYTE(steps, 3U), LORA_BYTE(steps, 2U), LORA_BYTE(steps, 1U),
                                  LORA_BYTE(steps, 0U) };
    /* Each half of the word goes to the upper half of a byte. */
    const uint8_t sync_word[] = { (uint8_t)((settings->sync_word & 0xF0U) | 0x04U),
                                  (uint8_t)((settings->sync_word << 4) | 0x04U) };
#if (LORA_TCXO_MV != 0)
    /* The time it gets, in steps of 15.625 us. */
    const uint32_t wait = (LORA_TCXO_US * 64U) / 1000U;
    const uint8_t tcxo[] = { LORA_TCXO_CODE, LORA_BYTE(wait, 2U), LORA_BYTE(wait, 1U),
                             LORA_BYTE(wait, 0U) };
#endif
    const uint8_t all[] = { 0x7FU };
    const uint8_t regulator[] = { LORA_DCDC };
    const uint8_t type[] = { 1U };
    const uint8_t image[] = { LORA_IMAGE_FIRST(settings->frequency),
                              LORA_IMAGE_LAST(settings->frequency) };
    const uint8_t zeros[] = { 0U, 0U };
    const uint8_t crystal[] = { 1U };
    const uint8_t gain[] = { 0x96U };
    const uint8_t irq[] = { LORA_BYTE(LORA_IRQ_ALL, 1U), LORA_BYTE(LORA_IRQ_ALL, 0U),
                            0U, LORA_IRQ_RECEIVED, 0U, 0U, 0U, 0U };
    uint8_t echo[] = { 0U, 0U };
    uint8_t errors[] = { 0U, 0U };
    lora_err_t err = LORA_ERR_NONE;

    lora_bus_reset();
    lora_standby();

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
#if (LORA_TCXO_MV != 0)
        lora_command(LORA_CMD_TCXO, tcxo, 4U);
#endif
        /* Without its TCXO the chip did not start well, and has noted that. */
        lora_command(LORA_CMD_CLEAR_ERRORS, zeros, 2U);
        lora_command(LORA_CMD_CALIBRATE, all, 1U);
        lora_command(LORA_CMD_REGULATOR, regulator, 1U);
        lora_command(LORA_CMD_STANDBY, crystal, 1U);
        lora_ask(LORA_CMD_GET_ERRORS, errors, 2U);
        err = lora_bus_result();
    }

    if ((err == LORA_ERR_NONE) && ((errors[1] & LORA_ERROR_CRYSTAL) != 0U))
    {
        err = LORA_ERR_CRYSTAL;
    }

    if (err == LORA_ERR_NONE)
    {
        lora_command(LORA_CMD_PACKET_TYPE, type, 1U);
        lora_command(LORA_CMD_FREQUENCY, frequency, 4U);
        lora_command(LORA_CMD_IMAGE, image, 2U);
        lora_set_output();
        lora_set_modulation();
        lora_command(LORA_CMD_BUFFER_BASE, zeros, 2U);

        /* Receive 2 dB better, for 0.7 mA more. */
        lora_put(LORA_REG_GAIN, gain, 1U);

        /* DIO1 goes high for a packet that came in. It may wake the STM32 from its sleep. */
        lora_command(LORA_CMD_SET_IRQ, irq, 8U);

#if (LORA_DIO2_SWITCH != 0)
        lora_command(LORA_CMD_DIO2_SWITCH, crystal, 1U);
#endif
        err = lora_bus_result();
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief The chip's code of a bandwidth.
 *
 * @param[in]  spreading  The spreading factor.
 * @param[in]  bandwidth  In Hz.
 * @param[out] code       The code.
 * @return LORA_ERR_NONE, or LORA_ERR_UNSUPPORTED.
 */
lora_err_t lora_chip_bandwidth(uint8_t spreading, uint32_t bandwidth, uint8_t *code)
{
    const lora_bandwidth_t *entry = lora_bandwidths;
    bool possible = true;

#if (LORA_CHIP == LORA_CHIP_LLCC68)
    /* This is what makes it cheaper: SF9 at most for 125 kHz, SF10 for 250 and SF11 for 500. */
    possible = (spreading <= 9U) || ((spreading == 10U) && (bandwidth >= 250000U)) ||
               ((spreading == 11U) && (bandwidth >= 500000U));
#else
    (void)spreading;
#endif

    while ((entry->hz != 0U) && (entry->hz != bandwidth))
    {
        entry++;
    }

    *code = entry->code;

    return (possible && (entry->hz != 0U)) ? LORA_ERR_NONE : LORA_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief Listen, until told otherwise.
 *
 * @return LORA_ERR_NONE or LORA_ERR_SPI.
 */
lora_err_t lora_chip_listen(void)
{
    const uint8_t forever[] = { 0xFFU, 0xFFU, 0xFFU };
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
    /* Four symbols, and the thresholds Semtech gives. */
    const uint8_t params[] = { 0x02U, (uint8_t)(lora.priv.settings.spreading + 13U), 10U, 0U,
                               0U, 0U, 0U };
    const uint8_t flags[] = { 0xFFU, 0xFFU };

    lora_standby();
    lora_command(LORA_CMD_CHECK_PARAMS, params, 7U);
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
    const uint8_t no_timeout[] = { 0U, 0U, 0U };
    const uint8_t flags[] = { 0xFFU, 0xFFU };
    const uint8_t head[] = { LORA_CMD_WRITE_BUFFER, 0U };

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
    uint8_t strength[] = { 0U, 0U, 0U };
    uint32_t size = 0U;

    lora_ask(LORA_CMD_GET_PACKET, packet, 2U);
    lora_ask(LORA_CMD_GET_STRENGTH, strength, 3U);

    size = packet[0];
    *len = 0U;

    if (size <= LORA_FRAME_MAX)
    {
        const uint8_t head[] = { LORA_CMD_READ_BUFFER, packet[1], 0U };

        lora_bus_get(head, 3U, frame, packet[0]);
        *len = packet[0];
    }

    *rssi = (int16_t)(-(int16_t)(strength[0] / 2U));
    *snr = (int8_t)((int8_t)strength[1] / 4);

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
    const uint8_t forever[] = { 0xFFU, 0xFFU, 0xFFU };
    uint8_t bytes[] = { 0U, 0U, 0U, 0U };

    /* With both off, the receiver hears nothing but its own noise. */
    lora_standby();
    lora_change(LORA_REG_ANALOG_LNA, 0x01U, 0U);
    lora_change(LORA_REG_ANALOG_MIXER, 0x80U, 0U);
    lora_command(LORA_CMD_RECEIVE, forever, 3U);
    osal_delay_ms(10U);
    lora_get(LORA_REG_NOISE, bytes, 4U);

    lora_standby();
    lora_change(LORA_REG_ANALOG_LNA, 0U, 0x01U);
    lora_change(LORA_REG_ANALOG_MIXER, 0U, 0x80U);

    *noise = ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) |
             bytes[3];

    return lora_chip_listen();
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
 * @brief Change some bits of a register.
 *
 * @param[in] address  Which one.
 * @param[in] clear    The bits to clear.
 * @param[in] set      The bits to set.
 */
static void lora_change(uint16_t address, uint8_t clear, uint8_t set)
{
    uint8_t value = 0U;

    lora_get(address, &value, 1U);
    value = (uint8_t)((value & (uint8_t)~clear) | set);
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
    const uint8_t params[] = { 0U, LORA_PREAMBLE, 0U, len, 1U, 0U };

    lora_command(LORA_CMD_PACKET_PARAMS, params, 6U);

    /* From Semtech's list of faults: this bit has to be 1 for normal IQ, and some chips lose it. */
    lora_change(LORA_REG_INVERT, 0U, 0x04U);
}

/*****************************************************************************************************/
/**
 * @brief Set the output and its power.
 */
static void lora_set_output(void)
{
#if (LORA_PA == LORA_PA_HIGH)
    const uint8_t pa[] = { 4U, 7U, 0U, 1U };
#else
    const uint8_t pa[] = { 4U, 0U, 1U, 1U };
#endif
    /* With 200 us to rise and to fall. */
    const uint8_t power[] = { (uint8_t)lora.priv.settings.power, 0x04U };

#if (LORA_PA == LORA_PA_HIGH)
    /* From the same list: without it the chip gives less power into an antenna that does not fit. */
    lora_change(LORA_REG_CLAMP, 0U, 0x1EU);
#endif
    lora_command(LORA_CMD_PA, pa, 4U);
    lora_command(LORA_CMD_POWER, power, 2U);
}

/*****************************************************************************************************/
/**
 * @brief Set spreading factor, bandwidth and coding rate.
 */
static void lora_set_modulation(void)
{
    const lora_settings_t *settings = &lora.priv.settings;
    bool slow = lora_slow();
    uint8_t modem[] = { settings->spreading, 0U, (uint8_t)(settings->coding - 4U), slow ? 1U : 0U };

    (void)lora_chip_bandwidth(settings->spreading, settings->bandwidth, &modem[1]);
    lora_command(LORA_CMD_MODEM, modem, 4U);

    /* From the same list: at 500 kHz the signal is not clean unless this bit is 0. */
    if (settings->bandwidth == 500000U)
    {
        lora_change(LORA_REG_MODULATION, 0x04U, 0U);
    }
    else
    {
        lora_change(LORA_REG_MODULATION, 0U, 0x04U);
    }
}

#endif /* LORA_CHIP */
