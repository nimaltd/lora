/**
 * @file        fake_lr11xx.c
 * @brief       An LR1121, LR1120 or LR1110 for the tests.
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

#include "fake_air.h"
#include <string.h>

#if (LORA_CHIP == LORA_CHIP_LR11XX)

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static uint32_t chip_flags(uint8_t events);
static void     chip_len(const chip_t *chip, uint32_t len);
static void     chip_modem(chip_t *chip);
static void     chip_reply(chip_t *chip, const uint8_t *data, uint32_t len);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief The state after a reset.
 *
 * @param[in,out] chip  The chip.
 */
void chip_family_power_on(chip_t *chip)
{
    chip->version = (chip->version != 0U) ? chip->version : 3U;
    chip->errors = (chip->needs_mv != 0U) ? 0x20U : 0U;
    chip->calibrated = (chip->needs_mv == 0U);
    chip->busy = air_now + 280000U;
    chip->radio.sync_word = 0x12U;
}

/*****************************************************************************************************/
/**
 * @brief One byte in, and one out: the answer to the command before, or the status.
 *
 * @param[in,out] chip  The chip.
 * @param[in]     in    The byte that comes in.
 * @return The one that goes out.
 */
uint8_t chip_byte(chip_t *chip, uint8_t in)
{
    static const uint8_t modes[] = { 0U, 1U, 4U, 5U, 1U };
    uint32_t n = chip->spi_count;
    uint32_t flags = chip_flags(chip->events);
    const uint8_t status[] = { 0x04U, (uint8_t)(modes[chip->mode] << 1), 0U, 0U, (uint8_t)(flags >> 8),
                               (uint8_t)flags };
    uint8_t out = 0U;

    (void)in;

    if (chip->answer_len != 0U)
    {
        out = (n == 0U) ? 0x06U : ((n <= chip->answer_len) ? chip->answer[n - 1U] : 0U);
    }
    else
    {
        out = (n < 6U) ? status[n] : 0U;
    }

    return out;
}

/*****************************************************************************************************/
/**
 * @brief CS went high: do what spi_in says.
 *
 * @param[in,out] chip  The chip.
 */
void chip_command(chip_t *chip)
{
    static const uint16_t volts[] = { 1600U, 1700U, 1800U, 2200U, 2400U, 2700U, 3000U, 3300U };
    static const uint8_t peaks[] = { 50U, 55U, 55U, 59U, 61U, 65U };
    const uint8_t *in = chip->spi_in;
    uint32_t len = chip->spi_count;
    chip_radio_t *radio = &chip->radio;
    bool clock = (chip->needs_mv == 0U) || (chip->tcxo_mv == chip->needs_mv);
    uint32_t code = ((uint32_t)in[0] << 8) | in[1];
    uint8_t reply[256];
    bool asked = (chip->answer_len != 0U);

    chip->busy = air_now + 30U;
    chip->answer_len = 0U;

    if ((in[0] == 0U) && ((len < 2U) || (in[1] == 0U)))
    {
        /* Not a command: it took the answer, or the status. */
        for (uint32_t i = 0U; i < len; i++)
        {
            if (in[i] != 0U)
            {
                chip_wrong("sends something while it takes an answer", in[i]);
            }
        }
    }
    else
    {
        if (asked)
        {
            chip_wrong("does not take the answer it asked for", code);
        }

        switch (code)
        {
            case 0x0101U: /* GetVersion */
                chip_len(chip, 2U);
                reply[0] = 0x22U;
                reply[1] = chip->version;
                reply[2] = 0x01U;
                reply[3] = 0x03U;
                chip_reply(chip, reply, 4U);
                break;

            case 0x0109U: /* WriteBuffer8 */
                for (uint32_t i = 2U; i < len; i++)
                {
                    chip->buffer[(i - 2U) & 0xFFU] = in[i];
                }
                break;

            case 0x010AU: /* ReadBuffer8 */
                chip_len(chip, 4U);
                for (uint32_t i = 0U; i < in[3]; i++)
                {
                    reply[i] = chip->buffer[(in[2] + i) & 0xFFU];
                }
                chip_reply(chip, reply, in[3]);
                break;

            case 0x010CU: /* WriteRegMemMask32 */
                chip_len(chip, 14U);
                if ((in[2] != 0x00U) || (in[3] != 0xF3U) || (in[4] != 0x00U) || (in[5] != 0x54U) ||
                    (in[6] != 0x40U) || (in[7] != 0U) || (in[8] != 0U) || (in[9] != 0U) ||
                    (in[10] != 0U))
                {
                    chip_wrong("writes to the memory of the chip", in[5]);
                }
                chip->reg[0xF04] = 1U;
                break;

            case 0x010DU: /* GetErrors */
                chip_len(chip, 2U);
                reply[0] = 0U;
                reply[1] = chip->errors;
                chip_reply(chip, reply, 2U);
                break;

            case 0x010EU: /* ClearErrors */
                chip_len(chip, 2U);
                chip->errors = 0U;
                break;

            case 0x010FU: /* Calibrate */
                chip_len(chip, 3U);
                chip->errors |= clock ? 0U : 0x20U;
                chip->calibrated = clock && (in[2] == 0x3FU);
                chip->busy = air_now + 5000U + ((chip->needs_mv != 0U) ? chip->tcxo_us : 0U);
                break;

            case 0x0110U: /* SetRegMode */
                chip_len(chip, 3U);
                chip->dcdc = (in[2] == 1U);
                break;

            case 0x0111U: /* CalibImage */
                chip_len(chip, 4U);
                chip->image = ((in[2] * 4000000U) <= radio->hz) && ((in[3] * 4000000U) >= radio->hz);
                chip->busy = air_now + 1000U;
                break;

            case 0x0112U: /* SetDioAsRfSwitch */
                chip_len(chip, 10U);
                memcpy(chip->switches, &in[2], 8U);
                break;

            case 0x0113U: /* SetDioIrqParams */
                chip_len(chip, 10U);
                for (uint8_t bit = 1U; bit <= CHIP_PREAMBLE; bit = (uint8_t)(bit << 1))
                {
                    if ((chip_flags(bit) & (((uint32_t)in[4] << 8) | in[5])) != 0U)
                    {
                        chip->irq_pin |= bit;
                    }
                }
                break;

            case 0x0114U: /* ClearIrq */
                chip_len(chip, 6U);
                for (uint8_t bit = 1U; bit <= CHIP_PREAMBLE; bit = (uint8_t)(bit << 1))
                {
                    if ((chip_flags(bit) & (((uint32_t)in[4] << 8) | in[5])) != 0U)
                    {
                        chip->events &= (uint8_t)~bit;
                    }
                }
                break;

            case 0x0117U: /* SetTcxoMode */
                chip_len(chip, 6U);
                chip->tcxo_mv = volts[in[2] & 7U];
                chip->tcxo_us = ((uint32_t)in[3] << 16) | ((uint32_t)in[4] << 8) | in[5];
                chip->tcxo_us = (chip->tcxo_us * 3052U) / 100U;
                break;

            case 0x011BU: /* SetSleep */
                chip_len(chip, 7U);
                chip_mode(chip, CHIP_SLEEP);
                chip->busy = UINT64_MAX;
                break;

            case 0x011CU: /* SetStandby */
                chip_len(chip, 3U);
                chip_mode(chip, CHIP_STANDBY);
                if (in[2] != 0U)
                {
                    chip->errors |= clock ? 0U : 0x20U;
                }
                break;

            case 0x0120U: /* GetRandomNumber */
                chip_len(chip, 2U);
                for (uint32_t i = 0U; i < 4U; i++)
                {
                    reply[i] = chip_noise();
                }
                chip_reply(chip, reply, 4U);
                break;

            case 0x0203U: /* GetRxBufferStatus */
                chip_len(chip, 2U);
                reply[0] = chip->rx_len;
                reply[1] = chip->rx_at;
                chip_reply(chip, reply, 2U);
                break;

            case 0x0204U: /* GetPacketStatus */
                chip_len(chip, 2U);
                reply[0] = (uint8_t)(-chip->rx_rssi * 2);
                reply[1] = (uint8_t)(chip->rx_snr * 4);
                reply[2] = reply[0];
                chip_reply(chip, reply, 3U);
                break;

            case 0x0209U: /* SetRx */
                chip_len(chip, 5U);
                chip_modem(chip);
                if ((in[2] & in[3] & in[4]) != 0xFFU)
                {
                    chip_wrong("does not listen for ever", in[4]);
                }
                chip_mode(chip, CHIP_RECEIVE);
                break;

            case 0x020AU: /* SetTx */
                chip_len(chip, 5U);
                chip_modem(chip);
                chip_send(chip, 0U, chip->reg[0xF02]);
                break;

            case 0x020BU: /* SetRfFrequency */
                chip_len(chip, 6U);
                radio->hz = ((uint32_t)in[2] << 24) | ((uint32_t)in[3] << 16) |
                            ((uint32_t)in[4] << 8) | in[5];
                if ((radio->hz > 1000000000U) && (chip->version == 1U))
                {
                    chip_wrong("wants 2.4 GHz from an LR1110", radio->hz);
                }
                break;

            case 0x020DU: /* SetCadParams */
                chip_len(chip, 9U);
                if ((in[2] != 2U) || (in[3] != peaks[(radio->spreading - 7U) % 6U]) ||
                    (in[4] != 10U) || (in[5] != 0U))
                {
                    chip_wrong("looks at the air in another way than Semtech says", in[3]);
                }
                chip->reg[0xF03] = in[2];
                break;

            case 0x020EU: /* SetPacketType */
                chip_len(chip, 3U);
                chip->lora = (in[2] == 2U);
                break;

            case 0x020FU: /* SetModulationParams */
                chip_len(chip, 6U);
                if (!chip->lora)
                {
                    chip_wrong("sets the modem before it chose LoRa", 0U);
                }
                radio->spreading = in[2];
                radio->bandwidth = (in[3] == 3U) ? 62500U : (in[3] == 4U) ? 125000U :
                                   (in[3] == 5U) ? 250000U : (in[3] == 6U) ? 500000U :
                                   (in[3] == 0x0DU) ? 203125U : (in[3] == 0x0EU) ? 406250U :
                                   (in[3] == 0x0FU) ? 812500U : 1U;
                radio->coding    = (uint8_t)(4U + in[4]);
                radio->slow      = (in[5] != 0U);
                chip->modem = true;
                if (radio->bandwidth == 1U)
                {
                    chip_wrong("sets a bandwidth it does not know", in[3]);
                }
                break;

            case 0x0210U: /* SetPacketParams */
                chip_len(chip, 8U);
                if (!chip->lora)
                {
                    chip_wrong("sets the packet before it chose LoRa", 0U);
                }
                radio->preamble = (uint16_t)(((uint16_t)in[2] << 8) | in[3]);
                radio->header   = (in[4] == 0U);
                chip->reg[0xF02] = in[5];
                radio->crc      = (in[6] == 1U);
                radio->inverted = (in[7] != 0U);
                break;

            case 0x0211U: /* SetTxParams */
                chip_len(chip, 4U);
                radio->dbm = (int8_t)in[2];
                break;

            case 0x0215U: /* SetPaConfig */
                chip_len(chip, 6U);
                radio->high = (in[2] == 1U);
                chip->reg[0xF05] = in[2];
                if ((in[3] != (radio->high ? 1U : 0U)) || (in[4] != 4U) ||
                    (in[5] != (radio->high ? 7U : 0U)))
                {
                    chip_wrong("sets the output in another way than Semtech says", in[5]);
                }
                break;

            case 0x0218U: /* SetCad */
                chip_len(chip, 2U);
                chip_modem(chip);
                chip_check(chip, chip->reg[0xF03]);
                break;

            case 0x0227U: /* SetRxBoosted */
                chip_len(chip, 3U);
                chip->reg[0xF06] = in[2];
                break;

            case 0x022BU: /* SetLoRaSyncWord */
                chip_len(chip, 3U);
                radio->sync_word = in[2];
                break;

            default:
                chip_wrong("sends a command that there is not", code);
                break;
        }
    }
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief The interrupt flags of what happened.
 *
 * @param[in] events  CHIP_ bits.
 * @return The flags, as the chip has them.
 */
static uint32_t chip_flags(uint8_t events)
{
    uint32_t flags = 0U;

    flags |= ((events & CHIP_SENT) != 0U) ? 0x0004U : 0U;
    flags |= ((events & CHIP_RECEIVED) != 0U) ? 0x0008U : 0U;
    flags |= ((events & CHIP_PREAMBLE) != 0U) ? 0x0010U : 0U;
    flags |= ((events & CHIP_HEADER) != 0U) ? 0x0020U : 0U;
    flags |= ((events & CHIP_BROKEN) != 0U) ? 0x0080U : 0U;
    flags |= ((events & CHIP_CHECKED) != 0U) ? 0x0100U : 0U;
    flags |= ((events & CHIP_TAKEN) != 0U) ? 0x0200U : 0U;

    return flags;
}

/*****************************************************************************************************/
/**
 * @brief A command has so many bytes, and no other number.
 *
 * @param[in] chip  The chip.
 * @param[in] len   The bytes, with the command itself.
 */
static void chip_len(const chip_t *chip, uint32_t len)
{
    if (chip->spi_count != len)
    {
        chip_wrong("sends a command with too many or too few bytes",
                   ((uint32_t)chip->spi_in[0] << 8) | chip->spi_in[1]);
    }
}

/*****************************************************************************************************/
/**
 * @brief The radio goes on: is all of it set, with what Semtech does each time?
 *
 * @param[in,out] chip  The chip.
 */
static void chip_modem(chip_t *chip)
{
    const chip_radio_t *radio = &chip->radio;
    bool band = (radio->hz > 1000000000U);

    if (!chip->calibrated || !chip->lora || !chip->modem || (!chip->image && !band))
    {
        chip_wrong("uses a radio that is not set up", 0U);
    }

    if (band != (chip->reg[0xF05] == 2U))
    {
        chip_wrong("uses the output of the other band", chip->reg[0xF05]);
    }

    if (chip->reg[0xF04] == 0U)
    {
        chip_wrong("forgets the bit that keeps the signal clean", 0U);
    }

    chip->reg[0xF04] = 0U;
    chip->rx_next = 0U;
}

/*****************************************************************************************************/
/**
 * @brief The next transfer brings this answer.
 *
 * @param[in,out] chip  The chip.
 * @param[in]     data  The answer.
 * @param[in]     len   Its bytes.
 */
static void chip_reply(chip_t *chip, const uint8_t *data, uint32_t len)
{
    memcpy(chip->answer, data, len);
    chip->answer_len = len;
}

#endif /* LORA_CHIP */
