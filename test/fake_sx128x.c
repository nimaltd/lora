/**
 * @file        fake_sx128x.c
 * @brief       An SX1280 for the tests.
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

#if (LORA_CHIP == LORA_CHIP_SX128X)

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
    chip->reg[0x891] = 0x25U;
    chip->reg[0x944] = 0x14U;
    chip->reg[0x945] = 0x24U;
    chip->reg[0xF00] = 0x80U;
    chip->busy = air_now + 2000U;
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
    uint8_t status = (uint8_t)((modes[chip->mode] << 5) | 0x04U);
    uint8_t out = status;
    uint8_t answer[5] = { 0U };
    int16_t rssi = (int16_t)(chip->rx_rssi - ((chip->rx_snr < 0) ? chip->rx_snr : 0));
    bool asks = false;

    (void)in;

    if (n != 0U)
    {
        switch (command[0])
        {
            case 0x15U:
                asks = true;
                answer[0] = (uint8_t)(flags >> 8);
                answer[1] = (uint8_t)flags;
                break;

            case 0x17U:
                asks = true;
                answer[0] = chip->rx_len;
                answer[1] = chip->rx_at;
                break;

            case 0x1DU:
                asks = true;
                answer[0] = (uint8_t)(-rssi * 2);
                answer[1] = (uint8_t)(chip->rx_snr * 4);
                break;

            case 0x1FU:
                asks = true;
                answer[0] = chip_noise();
                break;

            default:
                break;
        }

        if ((command[0] == 0x19U) && (n >= 4U))
        {
            out = chip->reg[((((uint32_t)command[1] << 8) | command[2]) + n - 4U) & 0xFFFU];
        }
        else if ((command[0] == 0x1BU) && (n >= 3U))
        {
            out = chip->buffer[(command[1] + n - 3U) & 0xFFU];
        }
        else if (asks && (n >= 2U))
        {
            out = answer[(n - 2U) % 5U];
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
    const uint8_t *in = chip->spi_in;
    uint32_t len = chip->spi_count;
    chip_radio_t *radio = &chip->radio;
    uint16_t address = (uint16_t)(((uint16_t)in[1] << 8) | in[2]);

    chip->busy = air_now + 30U;

    switch (in[0])
    {
        case 0x15U: /* GetIrqStatus */
        case 0x17U: /* GetRxBufferStatus */
        case 0x1DU: /* GetPacketStatus */
            chip_len(chip, 4U);
            break;

        case 0x18U: /* WriteRegister */
            for (uint32_t i = 3U; i < len; i++)
            {
                chip->reg[(address + i - 3U) & 0xFFFU] = in[i];
            }
            break;

        case 0x19U: /* ReadRegister */
        case 0x1BU: /* ReadBuffer */
            break;

        case 0x1AU: /* WriteBuffer */
            for (uint32_t i = 2U; i < len; i++)
            {
                chip->buffer[(in[1] + i - 2U) & 0xFFU] = in[i];
            }
            break;

        case 0x1FU: /* GetRssiInst */
            chip_len(chip, 3U);
            break;

        case 0x80U: /* SetStandby */
            chip_len(chip, 2U);
            chip_mode(chip, CHIP_STANDBY);
            break;

        case 0x82U: /* SetRx */
            chip_len(chip, 4U);
            chip_modem(chip);
            if ((in[2] & in[3]) != 0xFFU)
            {
                chip_wrong("does not listen for ever", in[3]);
            }
            chip_mode(chip, CHIP_RECEIVE);
            break;

        case 0x83U: /* SetTx */
            chip_len(chip, 4U);
            chip_modem(chip);
            if ((in[2] | in[3]) != 0U)
            {
                chip_wrong("ends a packet after a time", in[3]);
            }
            chip_send(chip, chip->reg[0xF00], chip->reg[0xF02]);
            break;

        case 0x84U: /* SetSleep */
            chip_len(chip, 2U);
            chip_mode(chip, CHIP_SLEEP);
            chip->busy = UINT64_MAX;
            break;

        case 0x86U: /* SetRfFrequency */
            chip_len(chip, 4U);
            radio->hz = (uint32_t)(((((uint64_t)in[1] << 16) | ((uint64_t)in[2] << 8) | in[3]) *
                                    52000000U) >> 18);
            break;

        case 0x88U: /* SetCadParams */
            chip_len(chip, 2U);
            chip->reg[0xF03] = (uint8_t)(1U << (in[1] >> 5));
            break;

        case 0x8AU: /* SetPacketType */
            chip_len(chip, 2U);
            chip->lora = (in[1] == 1U);
            break;

        case 0x8BU: /* SetModulationParams */
            chip_len(chip, 4U);
            if (!chip->lora)
            {
                chip_wrong("sets the modem before it chose LoRa", 0U);
            }
            radio->spreading = in[1] >> 4;
            radio->bandwidth = (in[2] == 0x0AU) ? 1625000U : (in[2] == 0x18U) ? 812500U :
                               (in[2] == 0x26U) ? 406250U : (in[2] == 0x34U) ? 203125U : 1U;
            radio->coding    = (uint8_t)(4U + in[3]);

            /* The chip does that by itself. */
            radio->slow      = (radio->spreading > 10U);
            chip->modem = true;

            /* And it forgets this. */
            chip->reg[0x925] = 0U;
            chip->reg[0x93C] = 0U;

            if (((in[1] & 0x0FU) != 0U) || (radio->bandwidth == 1U))
            {
                chip_wrong("sets a modem it does not know", in[1]);
            }
            break;

        case 0x8CU: /* SetPacketParams */
            chip_len(chip, 8U);
            if (!chip->lora)
            {
                chip_wrong("sets the packet before it chose LoRa", 0U);
            }
            if (((in[1] >> 4) == 0U) || ((in[1] & 0x0FU) == 0U) || (in[6] != 0U) || (in[7] != 0U))
            {
                chip_wrong("sets a packet it does not know", in[1]);
            }
            radio->preamble = (uint16_t)((in[1] & 0x0FU) << (in[1] >> 4));
            radio->header   = (in[2] == 0x00U);
            chip->reg[0xF02] = in[3];
            radio->crc      = (in[4] == 0x20U);
            radio->inverted = (in[5] != 0x40U);
            break;

        case 0x8DU: /* SetDioIrqParams */
            chip_len(chip, 9U);
            if ((((uint16_t)in[1] << 8) | in[2]) != 0xB073U)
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

        case 0x8EU: /* SetTxParams */
            chip_len(chip, 3U);
            radio->dbm = (int8_t)(in[1] - 18);
            radio->high = true;
            if (in[1] > 31U)
            {
                chip_wrong("wants too much power", in[1]);
            }
            break;

        case 0x8FU: /* SetBufferBaseAddress */
            chip_len(chip, 3U);
            chip->reg[0xF00] = in[1];
            chip->reg[0xF01] = in[2];
            break;

        case 0x96U: /* SetRegulatorMode */
            chip_len(chip, 2U);
            chip->dcdc = (in[1] == 1U);
            break;

        case 0x97U: /* ClearIrqStatus */
            chip_len(chip, 3U);
            for (uint8_t bit = 1U; bit <= CHIP_PREAMBLE; bit = (uint8_t)(bit << 1))
            {
                if ((chip_flags(bit) & (((uint16_t)in[1] << 8) | in[2])) != 0U)
                {
                    chip->events &= (uint8_t)~bit;
                }
            }
            break;

        case 0xC0U: /* GetStatus */
            chip_len(chip, 2U);
            break;

        case 0xC5U: /* SetCad */
            chip_len(chip, 1U);
            chip_modem(chip);
            if (chip->reg[0xF03] == 0U)
            {
                chip_wrong("looks at the air, but was not told how", 0U);
            }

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
    flags |= ((events & CHIP_PREAMBLE) != 0U) ? 0x8000U : 0U;
    flags |= ((events & CHIP_HEADER) != 0U) ? 0x0010U : 0U;
    flags |= ((events & CHIP_BROKEN) != 0U) ? 0x0040U : 0U;
    flags |= ((events & CHIP_CHECKED) != 0U) ? 0x1000U : 0U;
    flags |= ((events & CHIP_TAKEN) != 0U) ? 0x2000U : 0U;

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
 * @brief The radio goes on: is all of it set, with what the datasheet asks for besides?
 *
 * @param[in,out] chip  The chip.
 */
static void chip_modem(chip_t *chip)
{
    chip_radio_t *radio = &chip->radio;
    uint8_t high = chip->reg[0x944];
    uint8_t low = chip->reg[0x945];

    if (!chip->lora || !chip->modem)
    {
        chip_wrong("uses a radio that is not set up", 0U);
    }

    if (((high & 0x0FU) != 4U) || ((low & 0x0FU) != 4U))
    {
        chip_wrong("sets a sync word that is not one", high);
    }

    if (chip->reg[0x925] != ((radio->spreading < 9U) ? 0x37U : 0x32U))
    {
        chip_wrong("forgets the register for the spreading factor", chip->reg[0x925]);
    }

    if ((chip->reg[0x93C] & 0x01U) == 0U)
    {
        chip_wrong("forgets the correction of the frequency", chip->reg[0x93C]);
    }

    radio->sync_word = (uint8_t)((high & 0xF0U) | (low >> 4));
    chip->rx_next = chip->reg[0xF01];
}

#endif /* LORA_CHIP */
