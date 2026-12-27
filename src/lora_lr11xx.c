/**
 * @file        lora_lr11xx.c
 * @brief       LR1110, LR1120 and LR1121.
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

#if (LORA_CHIP == LORA_CHIP_LR11XX)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define LORA_CMD_VERSION        0x0101U
#define LORA_CMD_WRITE_BUFFER   0x0109U
#define LORA_CMD_READ_BUFFER    0x010AU
#define LORA_CMD_WRITE_MASKED   0x010CU
#define LORA_CMD_GET_ERRORS     0x010DU
#define LORA_CMD_CLEAR_ERRORS   0x010EU
#define LORA_CMD_CALIBRATE      0x010FU
#define LORA_CMD_REGULATOR      0x0110U
#define LORA_CMD_IMAGE          0x0111U
#define LORA_CMD_SWITCH         0x0112U
#define LORA_CMD_SET_IRQ        0x0113U
#define LORA_CMD_CLEAR_IRQ      0x0114U
#define LORA_CMD_TCXO           0x0117U
#define LORA_CMD_SLEEP          0x011BU
#define LORA_CMD_STANDBY        0x011CU
#define LORA_CMD_NOISE          0x0120U
#define LORA_CMD_GET_PACKET     0x0203U
#define LORA_CMD_GET_STRENGTH   0x0204U
#define LORA_CMD_RECEIVE        0x0209U
#define LORA_CMD_SEND           0x020AU
#define LORA_CMD_FREQUENCY      0x020BU
#define LORA_CMD_CHECK_PARAMS   0x020DU
#define LORA_CMD_PACKET_TYPE    0x020EU
#define LORA_CMD_MODEM          0x020FU
#define LORA_CMD_PACKET_PARAMS  0x0210U
#define LORA_CMD_POWER          0x0211U
#define LORA_CMD_PA             0x0215U
#define LORA_CMD_CHECK          0x0218U
#define LORA_CMD_GAIN           0x0227U
#define LORA_CMD_SYNC_WORD      0x022BU

#define LORA_IRQ_SENT           0x0004U
#define LORA_IRQ_RECEIVED       0x0008U
#define LORA_IRQ_PREAMBLE       0x0010U
#define LORA_IRQ_HEADER         0x0020U
#define LORA_IRQ_HEADER_BAD     0x0040U
#define LORA_IRQ_CRC            0x0080U
#define LORA_IRQ_CHECKED        0x0100U
#define LORA_IRQ_TAKEN          0x0200U

#define LORA_ERROR_CRYSTAL      0x20U   /* In the error bits: the 32 MHz did not start. */
#define LORA_STATUS_MODE        0x0EU   /* In the status: what the chip does.           */
#define LORA_STATUS_RECEIVES    0x08U

/* What the chip says it is. */
#define LORA_TYPE_LR1110        1U
#define LORA_TYPE_LR1121        3U

/*
 * ****************************************************************************************************
 * Constants
 * ****************************************************************************************************
*/

static const lora_bandwidth_t lora_bandwidths[] =
{
    { 62500U,  0x03U },
    { 125000U, 0x04U },
    { 250000U, 0x05U },
    { 500000U, 0x06U },
    { 203125U, 0x0DU },
    { 406250U, 0x0EU },
    { 812500U, 0x0FU },
    { 0U,      0U },
};

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static void lora_command(uint16_t command, const uint8_t *data, uint8_t len);
static void lora_ask(uint16_t command, uint8_t *answer, uint8_t len);
static void lora_standby(void);
static void lora_clear(void);
static void lora_clean(void);
static void lora_packet(uint8_t len);
static void lora_set_output(void);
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
 * @return LORA_ERR_NONE, LORA_ERR_NO_DEVICE, LORA_ERR_UNSUPPORTED, LORA_ERR_CRYSTAL or LORA_ERR_SPI.
 */
lora_err_t lora_chip_start(void)
{
    const lora_settings_t *settings = &lora.priv.settings;
    const uint8_t frequency[] = { LORA_BYTE(settings->frequency, 3U),
                                  LORA_BYTE(settings->frequency, 2U),
                                  LORA_BYTE(settings->frequency, 1U),
                                  LORA_BYTE(settings->frequency, 0U) };
    /* Those for its other radios, GNSS and WiFi, are left at none. */
    const uint8_t antenna[8] = { LORA_LR11XX_SWITCH };
#if (LORA_TCXO_MV != 0)
    /* The time it gets, in steps of 30.52 us. */
    const uint32_t wait = (LORA_TCXO_US * 100U) / 3052U;
    const uint8_t tcxo[] = { LORA_TCXO_CODE, LORA_BYTE(wait, 2U), LORA_BYTE(wait, 1U),
                             LORA_BYTE(wait, 0U) };
#endif
    const uint8_t all[] = { 0x3FU };
    const uint8_t regulator[] = { LORA_DCDC };
    const uint8_t type[] = { 2U };
    const uint8_t image[] = { LORA_IMAGE_FIRST(settings->frequency),
                              LORA_IMAGE_LAST(settings->frequency) };
    const uint8_t on[] = { 1U };
    const uint8_t irq[] = { 0U, 0U, 0U, LORA_IRQ_RECEIVED, 0U, 0U, 0U, 0U };
    uint8_t version[] = { 0U, 0U, 0U, 0U };
    uint8_t errors[] = { 0U, 0U };
    lora_err_t err = LORA_ERR_NONE;

    lora_bus_reset();
    lora_standby();
    lora_ask(LORA_CMD_VERSION, version, 4U);
    err = lora_bus_result();

    if ((err == LORA_ERR_NONE) &&
        ((version[1] < LORA_TYPE_LR1110) || (version[1] > LORA_TYPE_LR1121)))
    {
        err = LORA_ERR_NO_DEVICE;
    }

    if ((err == LORA_ERR_NONE) && (version[1] == LORA_TYPE_LR1110) &&
        LORA_HIGH_BAND(settings->frequency))
    {
        err = LORA_ERR_UNSUPPORTED;
    }

    if (err == LORA_ERR_NONE)
    {
        lora_command(LORA_CMD_REGULATOR, regulator, 1U);
        lora_command(LORA_CMD_SWITCH, antenna, 8U);
#if (LORA_TCXO_MV != 0)
        lora_command(LORA_CMD_TCXO, tcxo, 4U);
#endif
        /* Without its TCXO the chip did not start well, and has noted that. */
        lora_command(LORA_CMD_CLEAR_ERRORS, on, 0U);
        lora_command(LORA_CMD_CALIBRATE, all, 1U);
        lora_command(LORA_CMD_STANDBY, on, 1U);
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

        if (!LORA_HIGH_BAND(settings->frequency))
        {
            lora_command(LORA_CMD_IMAGE, image, 2U);
        }

        lora_set_modulation();
        lora_set_output();
        lora_command(LORA_CMD_SYNC_WORD, &settings->sync_word, 1U);

        /* Receive 2 dB better, for 2 mA more. */
        lora_command(LORA_CMD_GAIN, on, 1U);

        /* DIO9 goes high for a packet that came in. It may wake the STM32 from its sleep. */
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
    const uint8_t forever[] = { 0xFFU, 0xFFU, 0xFFU };

    lora_standby();
    lora_packet(255U);
    lora_clear();
    lora_clean();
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
    /* What Semtech gives for two symbols, from SF7 to SF12. */
    static const uint8_t peaks[] = { 50U, 55U, 55U, 59U, 61U, 65U };
    const uint8_t params[] = { 2U, peaks[lora.priv.settings.spreading - 7U], 10U, 0U, 0U, 0U, 0U };

    lora_standby();
    lora_command(LORA_CMD_CHECK_PARAMS, params, 7U);
    lora_clear();
    lora_clean();
    lora_command(LORA_CMD_CHECK, params, 0U);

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

    lora_standby();
    lora_command(LORA_CMD_WRITE_BUFFER, frame, len);
    lora_packet(len);
    lora_clear();
    lora_clean();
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
    uint8_t status[] = { 0U, 0U, 0U, 0U, 0U, 0U };
    uint16_t irq = 0U;

    /* Two bytes of status and four of flags come without any command. */
    lora_bus_get(status, 0U, status, 6U);
    irq = (uint16_t)((uint16_t)((uint16_t)status[4] << 8) | status[5]);

    *events = 0U;

    if (irq != 0U)
    {
        /* Only those that were seen, not one that came meanwhile. */
        lora_command(LORA_CMD_CLEAR_IRQ, &status[2], 4U);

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
    uint8_t where[] = { 0U, 0U };
    uint8_t status = 0U;
    uint32_t size = 0U;

    lora_ask(LORA_CMD_GET_PACKET, packet, 2U);
    lora_ask(LORA_CMD_GET_STRENGTH, strength, 3U);

    size = packet[0];
    *len = 0U;

    if (size <= LORA_FRAME_MAX)
    {
        where[0] = packet[1];
        where[1] = packet[0];
        lora_command(LORA_CMD_READ_BUFFER, where, 2U);
        lora_bus_get(&status, 1U, frame, packet[0]);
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
    uint8_t status[] = { 0U, 0U };

    lora_bus_get(status, 0U, status, 2U);
    *yes = ((status[1] & LORA_STATUS_MODE) == LORA_STATUS_RECEIVES);

    return lora_bus_result();
}

/*****************************************************************************************************/
/**
 * @brief Put the chip to sleep, at 0.8 uA. It forgets all.
 *
 * @return LORA_ERR_NONE or LORA_ERR_SPI.
 */
lora_err_t lora_chip_sleep(void)
{
    const uint8_t cold[] = { 0U, 0U, 0U, 0U, 0U };

    lora_standby();
    lora_command(LORA_CMD_SLEEP, cold, 5U);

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
    uint8_t bytes[] = { 0U, 0U, 0U, 0U };

    lora_ask(LORA_CMD_NOISE, bytes, 4U);

    *noise = ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) |
             bytes[3];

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
static void lora_command(uint16_t command, const uint8_t *data, uint8_t len)
{
    const uint8_t head[] = { LORA_BYTE(command, 1U), LORA_BYTE(command, 0U) };

    lora_bus_send(head, 2U, data, len);
}

/*****************************************************************************************************/
/**
 * @brief Send a command that has an answer.
 *
 * @param[in]  command  Which one.
 * @param[out] answer   The answer.
 * @param[in]  len      Its bytes.
 */
static void lora_ask(uint16_t command, uint8_t *answer, uint8_t len)
{
    /* The answer comes in a transfer of its own, after a byte of status. */
    const uint8_t status = 0U;

    lora_command(command, answer, 0U);
    lora_bus_get(&status, 1U, answer, len);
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
 * @brief Forget what happened until now.
 */
static void lora_clear(void)
{
    const uint8_t flags[] = { 0xFFU, 0xFFU, 0xFFU, 0xFFU };

    lora_command(LORA_CMD_CLEAR_IRQ, flags, 4U);
}

/*****************************************************************************************************/
/**
 * @brief Go around a fault of the chip: without this it may disturb the channels beside its own.
 */
static void lora_clean(void)
{
    /* Bit 30 of the register at 0x00F30054, to 0. Semtech does it before each use of the radio. */
    const uint8_t fix[] = { 0x00U, 0xF3U, 0x00U, 0x54U, 0x40U, 0U, 0U, 0U,
                                            0U, 0U, 0U, 0U };

    lora_command(LORA_CMD_WRITE_MASKED, fix, 12U);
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
}

/*****************************************************************************************************/
/**
 * @brief Set the output and its power.
 */
static void lora_set_output(void)
{
    /* At 2.4 GHz there is only one output. The high power one takes its supply from the battery. */
#if (LORA_PA == LORA_PA_HIGH)
    uint8_t pa[] = { 1U, 1U, 4U, 7U };
#else
    uint8_t pa[] = { 0U, 0U, 4U, 0U };
#endif
    /* With 48 us to rise and to fall. */
    const uint8_t power[] = { (uint8_t)lora.priv.settings.power, 0x02U };

    if (LORA_HIGH_BAND(lora.priv.settings.frequency))
    {
        pa[0] = 2U;
        pa[1] = 0U;
        pa[3] = 0U;
    }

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
}

#endif /* LORA_CHIP */
