/**
 * @file        fake_sx126x.c
 * @brief       An SX1262, SX1261 or LLCC68 for the tests.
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

#if (LORA_CHIP == LORA_CHIP_SX126X) || (LORA_CHIP == LORA_CHIP_LLCC68)

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static uint16_t chip_flags(uint8_t events);
static void     chip_len(const chip_t *chip, uint32_t len);
static void     chip_modem(chip_t *chip);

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
    chip->reg[0x736] = 0x09U;
    chip->reg[0x740] = 0x14U;
    chip->reg[0x741] = 0x24U;
    chip->reg[0x889] = 0x01U;
    chip->reg[0x8AC] = 0x94U;
    chip->reg[0x8D8] = 0xC8U;
    chip->reg[0x8E2] = 0x4DU;
    chip->reg[0x8E5] = 0xA0U;
    chip->reg[0xF00] = 0x80U;

    /* It tried its crystal, and there is none. */
    chip->errors = (chip->needs_mv != 0U) ? 0x20U : 0U;
    chip->calibrated = (chip->needs_mv == 0U);
    chip->busy = air_now + 3500U;
}

/*****************************************************************************************************/
/**
 * @brief One byte in, and one out.
 *
 * @param[in,out] chip  The chip.
 * @param[in]     in    The byte that comes in.
 * @return The one that goes out.
 */
uint8_t chip_byte(chip_t *chip, uint8_t in)
{
    static const uint8_t modes[] = { 0U, 2U, 5U, 6U, 2U };
    const uint8_t *command = chip->spi_in;
    uint32_t n = chip->spi_count;
    uint16_t flags = chip_flags(chip->events);
    uint8_t status = (uint8_t)((modes[chip->mode] << 4) | 0x02U);
    uint8_t out = status;
    uint8_t answer[4] = { 0U };

    (void)in;

    if (n != 0U)
    {
        switch (command[0])
        {
            case 0x12U:
                answer[0] = (uint8_t)(flags >> 8);
                answer[1] = (uint8_t)flags;
                break;

            case 0x13U:
                answer[0] = chip->rx_len;
                answer[1] = chip->rx_at;
                break;

            case 0x14U:
                answer[0] = (uint8_t)(-chip->rx_rssi * 2);
                answer[1] = (uint8_t)(chip->rx_snr * 4);
                answer[2] = answer[0];
                break;

            case 0x17U:
                answer[1] = chip->errors;
                break;

            default:
                break;
        }

        if ((command[0] == 0x1DU) && (n >= 4U))
        {
            uint32_t address = (((uint32_t)command[1] << 8) | command[2]) + n - 4U;

            out = ((address >= 0x819U) && (address <= 0x81CU)) ? chip_noise()
                                                               : chip->reg[address & 0xFFFU];
        }
        else if ((command[0] == 0x1EU) && (n >= 3U))
        {
            out = chip->buffer[(command[1] + n - 3U) & 0xFFU];
        }
        else if ((command[0] >= 0x12U) && (command[0] <= 0x17U) && (n >= 2U))
        {
            out = answer[(n - 2U) % 4U];
        }
        else
        {
            /* The status, all the time. */
        }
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
    const uint8_t *in = chip->spi_in;
    uint32_t len = chip->spi_count;
    chip_radio_t *radio = &chip->radio;
    bool clock = (chip->needs_mv == 0U) || (chip->tcxo_mv == chip->needs_mv);
    uint16_t address = (uint16_t)(((uint16_t)in[1] << 8) | in[2]);

    chip->busy = air_now + 30U;

    switch (in[0])
    {
        case 0x02U: /* ClearIrqStatus */
            chip_len(chip, 3U);
            for (uint8_t bit = 1U; bit <= CHIP_PREAMBLE; bit = (uint8_t)(bit << 1))
            {
                if ((chip_flags(bit) & (((uint16_t)in[1] << 8) | in[2])) != 0U)
                {
                    chip->events &= (uint8_t)~bit;
                }
            }
            break;

        case 0x07U: /* ClearDeviceErrors */
            chip_len(chip, 3U);
            chip->errors = 0U;
            break;

        case 0x08U: /* SetDioIrqParams */
            chip_len(chip, 9U);
            if ((((uint16_t)in[1] << 8) | in[2]) != 0x01F7U)
            {
                chip_wrong("leaves out or adds an interrupt", ((uint32_t)in[1] << 8) | in[2]);
            }
            for (uint8_t bit = 1U; bit <= CHIP_PREAMBLE; bit = (uint8_t)(bit << 1))
            {
                if ((chip_flags(bit) & (((uint16_t)in[3] << 8) | in[4])) != 0U)
                {
                    chip->irq_pin |= bit;
                }
            }
            break;

        case 0x0DU: /* WriteRegister */
            for (uint32_t i = 3U; i < len; i++)
            {
                chip->reg[(address + i - 3U) & 0xFFFU] = in[i];
            }
            break;

        case 0x0EU: /* WriteBuffer */
            for (uint32_t i = 2U; i < len; i++)
            {
                chip->buffer[(in[1] + i - 2U) & 0xFFU] = in[i];
            }
            break;

        case 0x12U: /* GetIrqStatus */
        case 0x13U: /* GetRxBufferStatus */
        case 0x17U: /* GetDeviceErrors */
            chip_len(chip, 4U);
            break;

        case 0x14U: /* GetPacketStatus */
            chip_len(chip, 5U);
            break;

        case 0x1DU: /* ReadRegister */
        case 0x1EU: /* ReadBuffer */
            break;

        case 0x80U: /* SetStandby */
            chip_len(chip, 2U);
            chip_mode(chip, CHIP_STANDBY);
            if (in[1] != 0U)
            {
                chip->errors |= clock ? 0U : 0x20U;
                chip->busy = air_now + 300U;
            }
            break;

        case 0x82U: /* SetRx */
            chip_len(chip, 4U);
            chip_modem(chip);
            if ((in[1] & in[2] & in[3]) != 0xFFU)
            {
                chip_wrong("does not listen for ever", in[3]);
            }
            chip_mode(chip, CHIP_RECEIVE);
            break;

        case 0x83U: /* SetTx */
            chip_len(chip, 4U);
            chip_modem(chip);
            chip_send(chip, chip->reg[0xF00], chip->reg[0xF02]);
            break;

        case 0x84U: /* SetSleep */
            chip_len(chip, 2U);
            chip_mode(chip, CHIP_SLEEP);
            chip->busy = UINT64_MAX;
            break;

        case 0x86U: /* SetRfFrequency */
            chip_len(chip, 5U);
            radio->hz = (uint32_t)(((((uint64_t)in[1] << 24) | ((uint64_t)in[2] << 16) |
                                     ((uint64_t)in[3] << 8) | in[4]) * 32000000U) >> 25);
            break;

        case 0x88U: /* SetCadParams */
            chip_len(chip, 8U);
            if ((in[1] != 2U) || (in[2] != (radio->spreading + 13U)) || (in[3] != 10U) ||
                (in[4] != 0U))
            {
                chip_wrong("looks at the air in another way than Semtech says", in[2]);
            }
            chip->reg[0xF03] = 4U;
            break;

        case 0x89U: /* Calibrate */
            chip_len(chip, 2U);
            chip->errors |= clock ? 0U : 0x20U;
            chip->calibrated = clock && (in[1] == 0x7FU);
            chip->busy = air_now + 3500U + ((chip->needs_mv != 0U) ? chip->tcxo_us : 0U);
            break;

        case 0x8AU: /* SetPacketType */
            chip_len(chip, 2U);
            chip->lora = (in[1] == 1U);
            break;

        case 0x8BU: /* SetModulationParams */
            chip_len(chip, 5U);
            if (!chip->lora)
            {
                chip_wrong("sets the modem before it chose LoRa", 0U);
            }
            radio->spreading = in[1];
            radio->bandwidth = (in[2] == 3U) ? 62500U : (125000U << ((in[2] - 4U) & 3U));
            radio->coding    = (uint8_t)(4U + in[3]);
            radio->slow      = (in[4] != 0U);
            chip->modem = true;
#if (LORA_CHIP == LORA_CHIP_LLCC68)
            if ((in[2] < 4U) || (in[1] > ((in[2] == 4U) ? 9U : ((in[2] == 5U) ? 10U : 11U))))
            {
                chip_wrong("wants more than an LLCC68 can do", in[1]);
            }
#endif
            if ((in[2] < 3U) || (in[2] > 6U))
            {
                chip_wrong("sets a bandwidth it does not know", in[2]);
            }
            break;

        case 0x8CU: /* SetPacketParams */
            chip_len(chip, 7U);
            if (!chip->lora)
            {
                chip_wrong("sets the packet before it chose LoRa", 0U);
            }
            radio->preamble = (uint16_t)(((uint16_t)in[1] << 8) | in[2]);
            radio->header   = (in[3] == 0U);
            chip->reg[0xF02] = in[4];
            radio->crc      = (in[5] == 1U);
            radio->inverted = (in[6] != 0U);
            break;

        case 0x8EU: /* SetTxParams */
            chip_len(chip, 3U);
            radio->dbm = (int8_t)in[1];
            break;

        case 0x8FU: /* SetBufferBaseAddress */
            chip_len(chip, 3U);
            chip->reg[0xF00] = in[1];
            chip->reg[0xF01] = in[2];
            break;

        case 0x95U: /* SetPaConfig */
            chip_len(chip, 5U);
            radio->high = (in[3] == 0U);
            if ((in[1] != 4U) || (in[2] != (radio->high ? 7U : 0U)) || (in[4] != 1U))
            {
                chip_wrong("sets the output in another way than Semtech says", in[2]);
            }
            break;

        case 0x96U: /* SetRegulatorMode */
            chip_len(chip, 2U);
            chip->dcdc = (in[1] == 1U);
            break;

        case 0x97U: /* SetDio3AsTcxoCtrl */
            chip_len(chip, 5U);
            chip->tcxo_mv = volts[in[1] & 7U];
            chip->tcxo_us = (((uint32_t)in[2] << 16) | ((uint32_t)in[3] << 8) | in[4]) * 125U / 8U;
            break;

        case 0x98U: /* CalibrateImage */
            chip_len(chip, 3U);
            chip->image = ((in[1] * 4000000U) <= radio->hz) && ((in[2] * 4000000U) >= radio->hz);
            chip->busy = air_now + 1000U;
            break;

        case 0x9DU: /* SetDio2AsRfSwitchCtrl */
            chip_len(chip, 2U);
            chip->dio2_switch = (in[1] == 1U);
            break;

        case 0xC0U: /* GetStatus */
            chip_len(chip, 2U);
            break;

        case 0xC5U: /* SetCad */
            chip_len(chip, 1U);
            chip_modem(chip);
            chip_check(chip, chip->reg[0xF03]);
            break;

        default:
            chip_wrong("sends a command that there is not", in[0]);
            break;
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
static uint16_t chip_flags(uint8_t events)
{
    uint16_t flags = 0U;

    flags |= ((events & CHIP_SENT) != 0U) ? 0x0001U : 0U;
    flags |= ((events & CHIP_RECEIVED) != 0U) ? 0x0002U : 0U;
    flags |= ((events & CHIP_PREAMBLE) != 0U) ? 0x0004U : 0U;
    flags |= ((events & CHIP_HEADER) != 0U) ? 0x0010U : 0U;
    flags |= ((events & CHIP_BROKEN) != 0U) ? 0x0040U : 0U;
    flags |= ((events & CHIP_CHECKED) != 0U) ? 0x0080U : 0U;
    flags |= ((events & CHIP_TAKEN) != 0U) ? 0x0100U : 0U;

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
        chip_wrong("sends a command with too many or too few bytes", chip->spi_in[0]);
    }
}

/*****************************************************************************************************/
/**
 * @brief The radio goes on: is all of it set, with what Semtech's list of faults asks for?
 *
 * @param[in,out] chip  The chip.
 */
static void chip_modem(chip_t *chip)
{
    chip_radio_t *radio = &chip->radio;
    uint8_t high = chip->reg[0x740];
    uint8_t low = chip->reg[0x741];

    if (!chip->calibrated || !chip->lora || !chip->modem || !chip->image)
    {
        chip_wrong("uses a radio that is not set up", 0U);
    }

    if (((high & 0x0FU) != 4U) || ((low & 0x0FU) != 4U))
    {
        chip_wrong("sets a sync word that is not one", high);
    }

    if ((chip->reg[0x736] & 0x04U) == 0U)
    {
        chip_wrong("forgets the bit for normal IQ", chip->reg[0x736]);
    }

    if (((chip->reg[0x889] & 0x04U) == 0U) != (radio->bandwidth == 500000U))
    {
        chip_wrong("forgets the bit for 500 kHz", chip->reg[0x889]);
    }

    if (radio->high && ((chip->reg[0x8D8] & 0x1EU) != 0x1EU))
    {
        chip_wrong("forgets the clamp of the high output", chip->reg[0x8D8]);
    }

    /* The noise is read with these two off, and they must be on again for all else. */
    if (chip->spi_in[0] != 0x82U)
    {
        if (((chip->reg[0x8E2] & 0x01U) == 0U) || ((chip->reg[0x8E5] & 0x80U) == 0U))
        {
            chip_wrong("leaves the receiver without its amplifier", 0U);
        }
    }

    radio->sync_word = (uint8_t)((high & 0xF0U) | (low >> 4));
    chip->rx_next = chip->reg[0xF01];
}

#endif /* LORA_CHIP */
