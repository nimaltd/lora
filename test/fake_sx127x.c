/**
 * @file        fake_sx127x.c
 * @brief       An SX1276 or SX1272 for the tests: registers, and nothing else.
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

#if (LORA_CHIP == LORA_CHIP_SX127X)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define SX1272(chip)            ((chip)->reg[0x42] == 0x22U)

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static void chip_write(chip_t *chip, uint8_t address, uint8_t value);
static void chip_look(chip_t *chip);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief What the registers hold after a reset, from the datasheet.
 *
 * @param[in,out] chip  The chip.
 */
void chip_family_power_on(chip_t *chip)
{
    chip->reg[0x01] = 0x09U;
    chip->reg[0x09] = 0x4FU;
    chip->reg[0x0B] = 0x2BU;
    chip->reg[0x0C] = 0x20U;
    chip->reg[0x0E] = 0x80U;
    chip->reg[0x1D] = 0x72U;
    chip->reg[0x1E] = 0x70U;
    chip->reg[0x1F] = 0x64U;
    chip->reg[0x21] = 0x08U;
    chip->reg[0x22] = 0x01U;
    chip->reg[0x23] = 0xFFU;
    chip->reg[0x31] = 0xC3U;
    chip->reg[0x33] = 0x27U;
    chip->reg[0x36] = 0x03U;
    chip->reg[0x37] = 0x0AU;
    chip->reg[0x39] = 0x12U;
    chip->reg[0x3B] = 0x1DU;
    chip->reg[0x42] = (chip->version != 0U) ? chip->version : 0x12U;
    chip->reg[0x4B] = 0x09U;
    chip->reg[0x4D] = 0x84U;
    chip->reg[0x58] = 0x09U;
    chip->reg[0x5A] = 0x84U;
    chip->busy = air_now;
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
    uint8_t address = 0U;
    uint8_t out = 0U;

    if (chip->spi_count != 0U)
    {
        /* More bytes go to or come from the registers after it, but for the FIFO. */
        address = chip->spi_in[0] & 0x7FU;
        address = (uint8_t)(address + ((address != 0U) ? (chip->spi_count - 1U) : 0U));

        if ((chip->spi_in[0] & 0x80U) != 0U)
        {
            chip_write(chip, address, in);
        }
        else if (address == 0U)
        {
            out = chip->buffer[chip->reg[0x0D]];
            chip->reg[0x0D]++;
        }
        else
        {
            chip_look(chip);
            out = chip->reg[address];
        }
    }

    return out;
}

/*****************************************************************************************************/
/**
 * @brief CS went high. All was done already.
 *
 * @param[in,out] chip  The chip.
 */
void chip_command(chip_t *chip)
{
    (void)chip;
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Write a register, and do what that does.
 *
 * @param[in,out] chip     The chip.
 * @param[in]     address  Which one.
 * @param[in]     value    What.
 */
static void chip_write(chip_t *chip, uint8_t address, uint8_t value)
{
    static const uint32_t bandwidths[] = { 7800U, 10400U, 15600U, 20800U, 31250U, 41700U, 62500U,
                                           125000U, 250000U, 500000U };
    chip_radio_t *radio = &chip->radio;
    uint8_t mode = chip->reg[0x01] & 0x07U;

    if (address == 0x00U)
    {
        if (mode == 0U)
        {
            chip_wrong("writes the FIFO of a chip that sleeps", 0U);
        }

        chip->buffer[chip->reg[0x0D]] = value;
        chip->reg[0x0D]++;
    }
    else if (address == 0x01U)
    {
        /* LoRa or FSK can only be changed asleep. */
        if (mode != 0U)
        {
            value = (uint8_t)((value & 0x7FU) | (chip->reg[0x01] & 0x80U));
        }

        chip->reg[0x01] = value;
        chip->lora = ((value & 0x80U) != 0U);

        if (((value & 0x07U) > 1U) && !chip->lora)
        {
            chip_wrong("uses the radio without LoRa", value);
        }

        /* What the registers say, in words. */
        radio->hz = (uint32_t)(((((uint64_t)chip->reg[0x06] << 16) | ((uint64_t)chip->reg[0x07] << 8) |
                                 chip->reg[0x08]) * 32000000U) >> 19);
        radio->spreading = chip->reg[0x1E] >> 4;
        radio->preamble  = (uint16_t)(((uint16_t)chip->reg[0x20] << 8) | chip->reg[0x21]);
        radio->sync_word = chip->reg[0x39];
        radio->inverted  = (chip->reg[0x33] != 0x27U) || (chip->reg[0x3B] != 0x1DU);
        radio->high      = ((chip->reg[0x09] & 0x80U) != 0U);

        if (SX1272(chip))
        {
            radio->bandwidth = 125000U << (chip->reg[0x1D] >> 6);
            radio->coding    = (uint8_t)(4U + ((chip->reg[0x1D] >> 3) & 0x07U));
            radio->header    = ((chip->reg[0x1D] & 0x04U) == 0U);
            radio->crc       = ((chip->reg[0x1D] & 0x02U) != 0U);
            radio->slow      = ((chip->reg[0x1D] & 0x01U) != 0U);
            radio->dbm       = (int8_t)(chip->reg[0x09] & 0x0FU);
            radio->dbm      += radio->high ? ((chip->reg[0x5A] == 0x87U) ? 5 : 2) : -1;
        }
        else
        {
            radio->bandwidth = bandwidths[(chip->reg[0x1D] >> 4) % 10U];
            radio->coding    = (uint8_t)(4U + ((chip->reg[0x1D] >> 1) & 0x07U));
            radio->header    = ((chip->reg[0x1D] & 0x01U) == 0U);
            radio->crc       = ((chip->reg[0x1E] & 0x04U) != 0U);
            radio->slow      = ((chip->reg[0x26] & 0x08U) != 0U);
            radio->dbm       = (int8_t)(chip->reg[0x09] & 0x0FU);
            radio->dbm      += radio->high ? ((chip->reg[0x4D] == 0x87U) ? 5 : 2) : 0;

            if (((value & 0x07U) > 1U) && (((value & 0x08U) != 0U) != (radio->hz < 525000000U)))
            {
                chip_wrong("uses the registers of the other band", value);
            }
        }

        switch (value & 0x07U)
        {
            case 0U:
                chip_mode(chip, CHIP_SLEEP);
                break;

            case 1U:
                chip_mode(chip, CHIP_STANDBY);
                break;

            case 3U:
                chip_send(chip, chip->reg[0x0E], chip->reg[0x22]);
                break;

            case 5U:
                chip->rx_next = chip->reg[0x0F];
                chip_mode(chip, CHIP_RECEIVE);
                break;

            case 7U:
                chip_check(chip, 2U);
                break;

            default:
                chip_wrong("sets a mode that is of no use", value);
                break;
        }
    }
    else if (address == 0x12U)
    {
        /* A 1 clears a flag. */
        chip_look(chip);
        chip->events &= ((value & 0x40U) != 0U) ? (uint8_t)~CHIP_RECEIVED : 0xFFU;
        chip->events &= ((value & 0x20U) != 0U) ? (uint8_t)~CHIP_BROKEN : 0xFFU;
        chip->events &= ((value & 0x10U) != 0U) ? (uint8_t)~CHIP_HEADER : 0xFFU;
        chip->events &= ((value & 0x08U) != 0U) ? (uint8_t)~CHIP_SENT : 0xFFU;
        chip->events &= ((value & 0x04U) != 0U) ? (uint8_t)~CHIP_CHECKED : 0xFFU;
        chip->events &= ((value & 0x01U) != 0U) ? (uint8_t)~CHIP_TAKEN : 0xFFU;
    }
    else
    {
        /* Most of them are for standby and sleep only. */
        if ((mode > 1U) && (address != 0x0DU))
        {
            chip_wrong("changes a register while the radio is on", address);
        }

        chip->reg[address] = value;
    }
}

/*****************************************************************************************************/
/**
 * @brief Bring the registers in step with what happened.
 *
 * @param[in,out] chip  The chip.
 */
static void chip_look(chip_t *chip)
{
    static const uint8_t modes[] = { 0U, 1U, 5U, 3U, 7U };
    uint8_t flags = 0U;
    int16_t zero = SX1272(chip) ? -139 : ((chip->radio.hz < 525000000U) ? -164 : -157);
    int16_t rssi = chip->rx_rssi;

    flags |= ((chip->events & CHIP_RECEIVED) != 0U) ? 0x40U : 0U;
    flags |= ((chip->events & CHIP_BROKEN) != 0U) ? 0x20U : 0U;
    flags |= ((chip->events & CHIP_HEADER) != 0U) ? 0x10U : 0U;
    flags |= ((chip->events & CHIP_SENT) != 0U) ? 0x08U : 0U;
    flags |= ((chip->events & CHIP_CHECKED) != 0U) ? 0x04U : 0U;
    flags |= ((chip->events & CHIP_TAKEN) != 0U) ? 0x01U : 0U;

    /* Below the noise it shows the noise. */
    rssi = (int16_t)(rssi - ((chip->rx_snr < 0) ? chip->rx_snr : 0));

    chip->reg[0x01] = (uint8_t)((chip->reg[0x01] & 0xF8U) | modes[chip->mode]);
    chip->reg[0x10] = chip->rx_at;
    chip->reg[0x12] = flags;
    chip->reg[0x13] = chip->rx_len;
    chip->reg[0x18] = (chip->hears || ((chip->preamble != 0U) &&
                                       !air_packets[chip->preamble - 1U].over)) ? 1U : 0U;
    chip->reg[0x19] = (uint8_t)(chip->rx_snr * 4);
    chip->reg[0x1A] = (uint8_t)(((rssi - zero) * 15) / 16);
    chip->reg[0x2C] = chip_noise();
}

#endif /* LORA_CHIP */
