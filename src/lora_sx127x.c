/**
 * @file        lora_sx127x.c
 * @brief       SX1272, SX1273 and SX1276 to SX1279.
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

#if (LORA_CHIP == LORA_CHIP_SX127X)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* The registers, and what is written there. */
#define LORA_REG_FIFO           0x00U
#define LORA_REG_MODE           0x01U
#define LORA_REG_FREQUENCY      0x06U   /* Three bytes.                                         */
#define LORA_REG_PA             0x09U
#define LORA_REG_CURRENT        0x0BU
#define LORA_REG_LNA            0x0CU
#define LORA_REG_FIFO_AT        0x0DU
#define LORA_REG_FIFO_SEND      0x0EU
#define LORA_REG_FIFO_RECEIVE   0x0FU
#define LORA_REG_FIFO_PACKET    0x10U   /* Where the last packet begins.                        */
#define LORA_REG_IRQ_MASK       0x11U
#define LORA_REG_IRQ            0x12U
#define LORA_REG_PACKET_LEN     0x13U
#define LORA_REG_SIGNAL         0x18U   /* What it hears right now.                             */
#define LORA_REG_PACKET_SNR     0x19U   /* And after it the strength.                           */
#define LORA_REG_MODEM_1        0x1DU
#define LORA_REG_MODEM_2        0x1EU
#define LORA_REG_PREAMBLE       0x20U   /* Two bytes.                                           */
#define LORA_REG_LEN            0x22U
#define LORA_REG_LEN_MAX        0x23U
#define LORA_REG_HOPPING        0x24U
#define LORA_REG_MODEM_3        0x26U
#define LORA_REG_RSSI_WIDE      0x2CU
#define LORA_REG_IF_1           0x2FU
#define LORA_REG_IF_2           0x30U
#define LORA_REG_DETECT         0x31U
#define LORA_REG_INVERT         0x33U
#define LORA_REG_HIGH_BW_1      0x36U
#define LORA_REG_THRESHOLD      0x37U
#define LORA_REG_SYNC_WORD      0x39U
#define LORA_REG_HIGH_BW_2      0x3AU
#define LORA_REG_INVERT_2       0x3BU
#define LORA_REG_PINS           0x40U
#define LORA_REG_VERSION        0x42U
#define LORA_REG_TCXO           0x4BU   /* An SX1272 has it at 0x58.                            */
#define LORA_REG_TCXO_72        0x58U
#define LORA_REG_PA_DAC         0x4DU   /* An SX1272 has it at 0x5A.                            */
#define LORA_REG_PA_DAC_72      0x5AU

#define LORA_WRITE              0x80U   /* In the address: this is written.                     */

#define LORA_MODE_LORA          0x80U
#define LORA_MODE_LOW_BAND      0x08U
#define LORA_MODE_SLEEP         0x00U
#define LORA_MODE_STANDBY       0x01U
#define LORA_MODE_SEND          0x03U
#define LORA_MODE_RECEIVE       0x05U
#define LORA_MODE_CHECK         0x07U

#define LORA_IRQ_RECEIVED       0x40U
#define LORA_IRQ_CRC            0x20U
#define LORA_IRQ_HEADER         0x10U
#define LORA_IRQ_SENT           0x08U
#define LORA_IRQ_CHECKED        0x04U
#define LORA_IRQ_TAKEN          0x01U

/* What the version register holds. Those of the family from SX1276 on have the same. */
#define LORA_VERSION_SX1276     0x12U
#define LORA_VERSION_SX1272     0x22U

/* Below this an SX1276 uses its low band input, which counts the strength from another zero. */
#define LORA_LOW_BAND_HZ        525000000U
#define LORA_RSSI_LOW           (-164)
#define LORA_RSSI_HIGH          (-157)
#define LORA_RSSI_SX1272        (-139)

/*
 * ****************************************************************************************************
 * Constants
 * ****************************************************************************************************
*/

static const lora_bandwidth_t lora_bandwidths[] =
{
    { 62500U,  6U },
    { 125000U, 7U },
    { 250000U, 8U },
    { 500000U, 9U },
    { 0U,      0U },
};

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static void    lora_put(uint8_t address, uint8_t value);
static uint8_t lora_get(uint8_t address);
static void    lora_mode(uint8_t mode);
static void    lora_set_output(void);
static void    lora_set_bandwidth(void);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Set up the chip from nothing, as lora.priv.settings says. It is in standby then.
 *
 * @return LORA_ERR_NONE, LORA_ERR_NO_DEVICE, LORA_ERR_UNSUPPORTED or LORA_ERR_SPI.
 */
lora_err_t lora_chip_start(void)
{
    const lora_settings_t *settings = &lora.priv.settings;
    /* The chip counts in steps of 32 MHz / 2^19, which is 61 Hz. */
    uint32_t steps = (uint32_t)(((uint64_t)settings->frequency << 19) / 32000000U);
    const uint8_t frequency[] = { LORA_REG_FREQUENCY | LORA_WRITE, LORA_BYTE(steps, 2U),
                                  LORA_BYTE(steps, 1U), LORA_BYTE(steps, 0U) };
    lora_err_t err = LORA_ERR_NONE;

    lora_bus_reset();
    lora.priv.version = lora_get(LORA_REG_VERSION);
    err = lora_bus_result();

    if ((err == LORA_ERR_NONE) && (lora.priv.version != LORA_VERSION_SX1276) &&
        (lora.priv.version != LORA_VERSION_SX1272))
    {
        err = LORA_ERR_NO_DEVICE;
    }

    if ((err == LORA_ERR_NONE) && (lora.priv.version == LORA_VERSION_SX1272) &&
        (settings->bandwidth < 125000U))
    {
        err = LORA_ERR_UNSUPPORTED;
    }

    if (err == LORA_ERR_NONE)
    {
        /* LoRa can only be chosen asleep, so the first of the two may do no more than that. */
        lora_mode(LORA_MODE_SLEEP);
        osal_delay_ms(1U);
        lora_mode(LORA_MODE_SLEEP);
#if (LORA_TCXO_MV != 0)
        lora_put((lora.priv.version == LORA_VERSION_SX1272) ? LORA_REG_TCXO_72 : LORA_REG_TCXO,
                 0x19U);
#endif
        lora_mode(LORA_MODE_STANDBY);
        osal_delay_ms(1U);

        lora_bus_send(frequency, 4U, NULL, 0U);
        lora_set_output();
        lora_set_bandwidth();

        lora_put(LORA_REG_LNA, 0x23U);
        lora_put(LORA_REG_FIFO_SEND, 0U);
        lora_put(LORA_REG_FIFO_RECEIVE, 0U);
        lora_put(LORA_REG_IRQ_MASK, 0U);
        lora_put(LORA_REG_PREAMBLE, 0U);
        lora_put(LORA_REG_PREAMBLE + 1U, LORA_PREAMBLE);
        lora_put(LORA_REG_LEN_MAX, 255U);
        lora_put(LORA_REG_HOPPING, 0U);
        lora_put(LORA_REG_INVERT, 0x27U);
        lora_put(LORA_REG_INVERT_2, 0x1DU);
        lora_put(LORA_REG_SYNC_WORD, settings->sync_word);
        lora_put(LORA_REG_THRESHOLD, 0x0AU);

        /* DIO0 goes high for a packet that came in. It may wake the STM32 from its sleep. */
        lora_put(LORA_REG_PINS, 0U);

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
    lora_mode(LORA_MODE_STANDBY);
    lora_put(LORA_REG_IRQ, 0xFFU);
    lora_mode(LORA_MODE_RECEIVE);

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
    lora_mode(LORA_MODE_STANDBY);
    lora_put(LORA_REG_IRQ, 0xFFU);
    lora_mode(LORA_MODE_CHECK);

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
    const uint8_t fifo = LORA_REG_FIFO | LORA_WRITE;

    lora_mode(LORA_MODE_STANDBY);
    lora_put(LORA_REG_IRQ, 0xFFU);
    lora_put(LORA_REG_FIFO_AT, 0U);
    lora_bus_send(&fifo, 1U, frame, len);
    lora_put(LORA_REG_LEN, len);
    lora_mode(LORA_MODE_SEND);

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
    uint8_t irq = lora_get(LORA_REG_IRQ);

    *events = 0U;

    if (irq != 0U)
    {
        /* A 1 clears a flag. Only those that were seen, not one that came meanwhile. */
        lora_put(LORA_REG_IRQ, irq);

        *events |= ((irq & LORA_IRQ_SENT) != 0U) ? LORA_EVENT_SENT : 0U;
        *events |= ((irq & LORA_IRQ_HEADER) != 0U) ? LORA_EVENT_INCOMING : 0U;
        *events |= ((irq & LORA_IRQ_CHECKED) != 0U) ? LORA_EVENT_CHECKED : 0U;
        *events |= ((irq & LORA_IRQ_TAKEN) != 0U) ? LORA_EVENT_TAKEN : 0U;

        if ((irq & LORA_IRQ_RECEIVED) != 0U)
        {
            *events |= ((irq & LORA_IRQ_CRC) != 0U) ? LORA_EVENT_BROKEN : LORA_EVENT_RECEIVED;
        }
    }
    else
    {
        /* It has no flag for a preamble, but tells while it hears one. */
        *events |= ((lora_get(LORA_REG_SIGNAL) & 0x01U) != 0U) ? LORA_EVENT_PREAMBLE : 0U;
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
    const uint8_t fifo = LORA_REG_FIFO;
    uint32_t size = lora_get(LORA_REG_PACKET_LEN);
    int8_t quarters = (int8_t)lora_get(LORA_REG_PACKET_SNR);
    int16_t strength = (int16_t)lora_get(LORA_REG_PACKET_SNR + 1U);

    *len = 0U;

    if (size <= LORA_FRAME_MAX)
    {
        lora_put(LORA_REG_FIFO_AT, lora_get(LORA_REG_FIFO_PACKET));
        lora_bus_get(&fifo, 1U, frame, (uint8_t)size);
        *len = (uint8_t)size;
    }

    *snr = (int8_t)(quarters / 4);

    /* The slope of the chip's scale is 16/15. Below the noise it shows the noise, not the packet. */
    strength = (int16_t)(((strength * 16) + 7) / 15);
    strength = (int16_t)(strength + ((*snr < 0) ? *snr : 0));

    if (lora.priv.version == LORA_VERSION_SX1272)
    {
        strength = (int16_t)(strength + LORA_RSSI_SX1272);
    }
    else if (lora.priv.settings.frequency < LORA_LOW_BAND_HZ)
    {
        strength = (int16_t)(strength + LORA_RSSI_LOW);
    }
    else
    {
        strength = (int16_t)(strength + LORA_RSSI_HIGH);
    }

    *rssi = strength;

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
    uint8_t mode = lora_get(LORA_REG_MODE);

    *yes = ((mode & LORA_MODE_LORA) != 0U) && ((mode & 0x07U) == LORA_MODE_RECEIVE);

    return lora_bus_result();
}

/*****************************************************************************************************/
/**
 * @brief Put the chip to sleep, at 0.2 uA.
 *
 * @return LORA_ERR_NONE or LORA_ERR_SPI.
 */
lora_err_t lora_chip_sleep(void)
{
    lora_mode(LORA_MODE_SLEEP);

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
    *noise = 0U;

    /* The last bit of the strength is a new one each millisecond. */
    for (uint8_t bit = 0U; bit < 32U; bit++)
    {
        osal_delay_ms(1U);
        *noise = (*noise << 1) | (lora_get(LORA_REG_RSSI_WIDE) & 1U);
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
 * @brief Write a register.
 *
 * @param[in] address  Which one.
 * @param[in] value    What.
 */
static void lora_put(uint8_t address, uint8_t value)
{
    const uint8_t write = address | LORA_WRITE;

    lora_bus_send(&write, 1U, &value, 1U);
}

/*****************************************************************************************************/
/**
 * @brief Read a register.
 *
 * @param[in] address  Which one.
 * @return What it holds, or 0 if the transfer went wrong.
 */
static uint8_t lora_get(uint8_t address)
{
    uint8_t value = 0U;

    lora_bus_get(&address, 1U, &value, 1U);

    return value;
}

/*****************************************************************************************************/
/**
 * @brief Change the mode.
 *
 * @param[in] mode  A LORA_MODE_ value from sleep to check.
 */
static void lora_mode(uint8_t mode)
{
    uint8_t band = 0U;

    if ((lora.priv.version == LORA_VERSION_SX1276) &&
        (lora.priv.settings.frequency < LORA_LOW_BAND_HZ))
    {
        band = LORA_MODE_LOW_BAND;
    }

    lora_put(LORA_REG_MODE, LORA_MODE_LORA | band | mode);
}

/*****************************************************************************************************/
/**
 * @brief Set the output and its power.
 */
static void lora_set_output(void)
{
    bool sx1272 = (lora.priv.version == LORA_VERSION_SX1272);
    uint8_t power = (uint8_t)lora.priv.settings.power;
    uint8_t dac = 0x84U;
    uint8_t current = 0x2BU;

#if (LORA_PA == LORA_PA_HIGH)
    if (power > 17U)
    {
        /* The last 3 dB come from a switch of their own, and need 140 mA instead of 100. */
        power = (uint8_t)(power - 3U);
        dac = 0x87U;
        current = 0x31U;
    }

    lora_put(LORA_REG_PA, sx1272 ? (uint8_t)(0x80U | (power - 2U)) :
                                   (uint8_t)(0xF0U | (power - 2U)));
#else
    /* An SX1272 counts from -1 dBm. An SX1276 from 0, if its highest is set to 15. */
    lora_put(LORA_REG_PA, sx1272 ? (uint8_t)(power + 1U) : (uint8_t)(0x70U | power));
#endif

    lora_put(LORA_REG_CURRENT, current);
    lora_put(sx1272 ? LORA_REG_PA_DAC_72 : LORA_REG_PA_DAC, dac);
}

/*****************************************************************************************************/
/**
 * @brief Set spreading factor, bandwidth and coding rate.
 */
static void lora_set_bandwidth(void)
{
    const lora_settings_t *settings = &lora.priv.settings;
    bool wide = (settings->bandwidth == 500000U);
    bool slow = lora_slow();
    uint8_t coding = (uint8_t)(settings->coding - 4U);
    uint8_t code = 0U;

    (void)lora_chip_bandwidth(settings->spreading, settings->bandwidth, &code);

    if (lora.priv.version == LORA_VERSION_SX1272)
    {
        /* Its codes begin at 125 kHz, and the CRC and the slow mode sit elsewhere. */
        lora_put(LORA_REG_MODEM_1, (uint8_t)(((code - 7U) << 6) | (uint8_t)(coding << 3) | 0x02U |
                                             (slow ? 0x01U : 0U)));
        lora_put(LORA_REG_MODEM_2, (uint8_t)((settings->spreading << 4) | 0x04U));
        lora_put(LORA_REG_DETECT, 0xC3U);
    }
    else
    {
        lora_put(LORA_REG_MODEM_1, (uint8_t)((code << 4) | (uint8_t)(coding << 1)));
        lora_put(LORA_REG_MODEM_2, (uint8_t)((settings->spreading << 4) | 0x04U));
        lora_put(LORA_REG_MODEM_3, (uint8_t)(0x04U | (slow ? 0x08U : 0U)));

        /* Two faults of the chip that Semtech's errata note goes around: strong signals beside the
           channel come through below 500 kHz, and at 500 kHz it does not hear as well as it can. */
        lora_put(LORA_REG_DETECT, wide ? 0xC3U : 0x43U);

        if (wide)
        {
            lora_put(LORA_REG_HIGH_BW_1, 0x02U);
            lora_put(LORA_REG_HIGH_BW_2, (settings->frequency < LORA_LOW_BAND_HZ) ? 0x7FU : 0x64U);
        }
        else
        {
            lora_put(LORA_REG_HIGH_BW_1, 0x03U);
            lora_put(LORA_REG_IF_1, 0x40U);
            lora_put(LORA_REG_IF_2, 0x00U);
        }
    }
}

#endif /* LORA_CHIP */
