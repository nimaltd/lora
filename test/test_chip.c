/**
 * @file        test_chip.c
 * @brief       The chip is set up and used as its datasheet says.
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
#include "tests.h"

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static const chip_radio_t* radio_is(uint8_t spreading, uint32_t bandwidth, uint8_t coding);
static uint32_t distance(uint32_t a, uint32_t b);

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief The chip of node 0 listens, and has this modem.
 *
 * @param[in] spreading  The spreading factor.
 * @param[in] bandwidth  In Hz.
 * @param[in] coding     5 to 8.
 * @return Its radio, to look at the rest.
 */
static const chip_radio_t* radio_is(uint8_t spreading, uint32_t bandwidth, uint8_t coding)
{
    const chip_t *chip = &air_nodes[0].chip;
    double symbol = 1000000.0 * (1U << spreading) / bandwidth;

    TEST_ASSERT_EQUAL(CHIP_RECEIVE, chip->mode);
    TEST_ASSERT_EQUAL_UINT8(spreading, chip->radio.spreading);
    TEST_ASSERT_EQUAL_UINT32(bandwidth, chip->radio.bandwidth);
    TEST_ASSERT_EQUAL_UINT8(coding, chip->radio.coding);
    TEST_ASSERT_EQUAL_UINT16(8U, chip->radio.preamble);
    TEST_ASSERT_TRUE(chip->radio.header);
    TEST_ASSERT_TRUE(chip->radio.crc);
    TEST_ASSERT_FALSE(chip->radio.inverted);

    /* 16.38 ms is the shortest symbol for which Semtech asks for it. */
    TEST_ASSERT_EQUAL(HIGH_BAND ? (spreading > 10U) : (symbol > 16000.0), chip->radio.slow);

    return &chip->radio;
}

/*****************************************************************************************************/
/**
 * @brief How far two numbers are apart.
 *
 * @param[in] a  One.
 * @param[in] b  The other one.
 * @return The difference.
 */
static uint32_t distance(uint32_t a, uint32_t b)
{
    return (a > b) ? (a - b) : (b - a);
}

/*****************************************************************************************************/
/**
 * @brief lora_init() does what lora_config.h says.
 */
static void test_init(void)
{
    const chip_t *chip = &air_nodes[0].chip;
    const chip_radio_t *radio = NULL;

    air_begin(1U);

#if (LORA_RANGE == LORA_RANGE_FAST)
    radio = radio_is(7U, HIGH_BAND ? 812500U : 125000U, 5U);
#elif (LORA_RANGE == LORA_RANGE_NORMAL)
    radio = radio_is(HIGH_BAND ? 10U : 9U, HIGH_BAND ? 406250U : 125000U, 5U);
#else
    radio = radio_is(12U, HIGH_BAND ? 203125U : 125000U, 5U);
#endif

    TEST_ASSERT_LESS_THAN_UINT32(200U, distance(LORA_FREQUENCY, radio->hz));
    TEST_ASSERT_EQUAL_HEX8(0x12U, radio->sync_word);
    TEST_ASSERT_EQUAL_INT8(LORA_POWER, radio->dbm);
    TEST_ASSERT_EQUAL(LORA_ANTENNA_RECEIVE, air_nodes[0].antenna);
#if defined(LORA_RESET_PORT)
    TEST_ASSERT_GREATER_THAN_UINT32(0U, chip->resets);
#endif

#if (LORA_CHIP == LORA_CHIP_SX127X)
    /* DIO0 is for a packet that came in, and nothing is hidden from the flags. */
    TEST_ASSERT_EQUAL_HEX8(0x00U, chip->reg[0x40]);
    TEST_ASSERT_EQUAL_HEX8(0x00U, chip->reg[0x11]);
    TEST_ASSERT_EQUAL_HEX8(0x23U, chip->reg[0x0C]);
    TEST_ASSERT_EQUAL_HEX8(0x0AU, chip->reg[0x37]);
    TEST_ASSERT_EQUAL_HEX8(0x00U, chip->reg[0x24]);
    TEST_ASSERT_EQUAL_HEX8(0x04U, chip->reg[0x26] & 0x04U);
    TEST_ASSERT_EQUAL_HEX8((LORA_TCXO_MV != 0) ? 0x19U : 0x09U, chip->reg[0x4B]);
#else
    TEST_ASSERT_EQUAL_HEX8(CHIP_RECEIVED, chip->irq_pin);
    TEST_ASSERT_EQUAL(LORA_DCDC, chip->dcdc);
#endif
#if (LORA_CHIP != LORA_CHIP_SX128X)
    TEST_ASSERT_EQUAL((LORA_PA == LORA_PA_HIGH) && !HIGH_BAND, radio->high);
#endif
#if (LORA_CHIP == LORA_CHIP_SX126X) || (LORA_CHIP == LORA_CHIP_LLCC68)
    TEST_ASSERT_EQUAL_HEX8(0x96U, chip->reg[0x8AC]);
    TEST_ASSERT_EQUAL(LORA_DIO2_SWITCH, chip->dio2_switch);
#endif
#if (LORA_CHIP == LORA_CHIP_SX128X)
    TEST_ASSERT_EQUAL_HEX8(0xC0U, chip->reg[0x891] & 0xC0U);
#endif
#if (LORA_CHIP == LORA_CHIP_LR11XX)
    static const uint8_t switches[8] = { LORA_LR11XX_SWITCH };

    TEST_ASSERT_EQUAL_HEX8_ARRAY(switches, chip->switches, 8U);
    TEST_ASSERT_EQUAL_HEX8(0x01U, chip->reg[0xF06]);
#endif
#if (LORA_CHIP == LORA_CHIP_SX126X) || (LORA_CHIP == LORA_CHIP_LLCC68) || \
    (LORA_CHIP == LORA_CHIP_LR11XX)
    TEST_ASSERT_EQUAL_UINT32(LORA_TCXO_MV, chip->tcxo_mv);
    TEST_ASSERT_UINT32_WITHIN(50U, (LORA_TCXO_MV != 0) ? 5000U : 0U, chip->tcxo_us);
#endif
}

#if (LORA_CHIP == LORA_CHIP_SX127X) && !defined(LORA_RESET_PORT)
/*****************************************************************************************************/
/**
 * @brief Without a RESET pin, nothing stays of what another program wrote into the chip.
 */
static void test_left_over(void)
{
    /* All that can be written and matters to LoRa. The 0 ends them. */
    static const uint8_t registers[] = {
        0x06U, 0x07U, 0x08U, 0x09U, 0x0BU, 0x0CU, 0x0EU, 0x0FU, 0x11U, 0x1DU, 0x1EU, 0x20U, 0x21U,
        0x23U, 0x24U, 0x26U, 0x2FU, 0x30U, 0x31U, 0x33U, 0x36U, 0x37U, 0x39U, 0x3BU, 0x40U, 0x4DU, 0U
    };
    chip_t *chip = &air_nodes[0].chip;
    uint8_t before[128];

    air_begin(1U);
    memcpy(before, chip->reg, sizeof(before));

    for (uint32_t i = 0U; registers[i] != 0U; i++)
    {
        chip->reg[registers[i]] ^= 0xFFU;
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_init(&air_nodes[0].spi, NODE(0U)));

    for (uint32_t i = 0U; registers[i] != 0U; i++)
    {
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(before[registers[i]], chip->reg[registers[i]], "a register");
    }
}

#endif
/*****************************************************************************************************/
/**
 * @brief Every range, also after another one.
 */
static void test_range(void)
{
    air_begin(1U);

#if (LORA_CHIP != LORA_CHIP_LLCC68)
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_range(LORA_RANGE_FAR));
    (void)radio_is(12U, HIGH_BAND ? 203125U : 125000U, 5U);
#else
    TEST_ASSERT_EQUAL(LORA_ERR_UNSUPPORTED, lora_set_range(LORA_RANGE_FAR));
#endif
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_range(LORA_RANGE_FAST));
    (void)radio_is(7U, HIGH_BAND ? 812500U : 125000U, 5U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_range(LORA_RANGE_NORMAL));
    (void)radio_is(HIGH_BAND ? 10U : 9U, HIGH_BAND ? 406250U : 125000U, 5U);

    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_range(0U));
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_range(4U));
    (void)radio_is(HIGH_BAND ? 10U : 9U, HIGH_BAND ? 406250U : 125000U, 5U);
}

/*****************************************************************************************************/
/**
 * @brief Every modem the chip has, and how long a packet is with it.
 */
static void test_modem(void)
{
    static const uint32_t low[] = { 62500U, 125000U, 250000U, 500000U, 0U };
    static const uint32_t high[] = { 203125U, 406250U, 812500U, 1625000U, 0U };
    static const uint8_t sizes[] = { 1U, 7U, 20U, 27U, 100U, 255U, 0U };
    const uint32_t *bandwidths = HIGH_BAND ? high : low;
    const chip_radio_t *radio = NULL;
    bool possible = true;
    uint32_t done = 0U;

    air_begin(1U);

    for (uint8_t spreading = 7U; spreading <= 12U; spreading++)
    {
        for (uint8_t i = 0U; bandwidths[i] != 0U; i++)
        {
            uint8_t coding = (uint8_t)(5U + ((spreading + i) % 4U));

#if (LORA_CHIP == LORA_CHIP_LLCC68)
            possible = (i == 1U) ? (spreading <= 9U) : (i == 2U) ? (spreading <= 10U) :
                       (i == 3U) ? (spreading <= 11U) : false;
#elif (LORA_CHIP == LORA_CHIP_LR11XX)
            possible = (bandwidths[i] != 1625000U);
#endif
            TEST_ASSERT_EQUAL(possible ? LORA_ERR_NONE : LORA_ERR_UNSUPPORTED,
                              lora_set_modem(spreading, bandwidths[i], coding));

            if (possible)
            {
                radio = radio_is(spreading, bandwidths[i], coding);
                done++;

                for (uint8_t j = 0U; sizes[j] != 0U; j++)
                {
                    TEST_ASSERT_UINT32_WITHIN(2U, (uint32_t)(air_time_us(radio, sizes[j]) / 1000.0),
                                              lora_packet_ms(sizes[j]));
                }

#if (LORA_CHIP == LORA_CHIP_SX127X)
                /* From Semtech's errata note, 2.1 and 2.3. */
                const uint8_t *reg = air_nodes[0].chip.reg;
                bool wide = (bandwidths[i] == 500000U);

                TEST_ASSERT_EQUAL_HEX8(wide ? 0xC3U : 0x43U, reg[0x31]);
                TEST_ASSERT_EQUAL_HEX8(wide ? 0x02U : 0x03U, reg[0x36]);

                /* The others do not use this one, and those that are wide not the next. */
                TEST_ASSERT_TRUE(!wide ||
                                 (reg[0x3A] == ((LORA_FREQUENCY < 525000000U) ? 0x7FU : 0x64U)));
                TEST_ASSERT_TRUE(wide || (reg[0x2F] == 0x40U));
#endif
            }
        }
    }

    TEST_ASSERT_GREATER_THAN_UINT32(9U, done);

    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_modem(6U, bandwidths[2], 5U));
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_modem(13U, bandwidths[2], 5U));
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_modem(7U, bandwidths[2], 4U));
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_modem(7U, bandwidths[2], 9U));
    TEST_ASSERT_EQUAL(LORA_ERR_UNSUPPORTED, lora_set_modem(7U, 100000U, 5U));
}

/*****************************************************************************************************/
/**
 * @brief The time of the config file's own comment, and what lora_air_time_ms() adds.
 */
static void test_air_time(void)
{
    TEST_ASSERT_EQUAL_UINT32(0U, lora_air_time_ms(20U));
    air_begin(1U);
    TEST_ASSERT_EQUAL_UINT32(lora_packet_ms((uint8_t)(20U + LORA_HEADER_SIZE + LORA_TAG_SIZE)),
                             lora_air_time_ms(20U));
    TEST_ASSERT_EQUAL_UINT32(lora_packet_ms(255U), lora_air_time_ms(255U));

#if (LORA_CHIP == LORA_CHIP_SX127X)
    /* What everybody's calculators say for 23 bytes. */
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_range(LORA_RANGE_FAST));
    TEST_ASSERT_UINT32_WITHIN(1U, 62U, lora_packet_ms(23U));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_range(LORA_RANGE_NORMAL));
    TEST_ASSERT_UINT32_WITHIN(1U, 206U, lora_packet_ms(23U));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_range(LORA_RANGE_FAR));
    TEST_ASSERT_UINT32_WITHIN(1U, 1483U, lora_packet_ms(23U));
#endif
}

/*****************************************************************************************************/
/**
 * @brief The frequency, and those the chip cannot do.
 */
static void test_frequency(void)
{
    static const uint32_t good[] = { 169400000U, 433920000U, 868100000U, 915000000U, 0U };
    static const uint32_t high[] = { 2400000000U, 2479000000U, 2500000000U, 0U };
    const uint32_t *some = HIGH_BAND ? high : good;
    uint32_t last = HIGH_BAND ? 2500000000U : 915000000U;

    air_begin(1U);

    for (uint8_t i = 0U; some[i] != 0U; i++)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_frequency(some[i]));
        TEST_ASSERT_LESS_THAN_UINT32(200U, distance(some[i], air_nodes[0].chip.radio.hz));
        TEST_ASSERT_EQUAL(CHIP_RECEIVE, air_nodes[0].chip.mode);
    }

    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_frequency(1300000000U));
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_frequency(100000000U));
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_frequency(2600000000U));
    TEST_ASSERT_LESS_THAN_UINT32(200U, distance(last, air_nodes[0].chip.radio.hz));
}

/*****************************************************************************************************/
/**
 * @brief All powers of the output, and one more on each side.
 */
static void test_power(void)
{
    int8_t least = 2;
    int8_t most = 20;

#if (LORA_CHIP == LORA_CHIP_SX127X) && (LORA_PA == LORA_PA_LOW)
    least = 0;
    most = 14;
#elif (LORA_CHIP == LORA_CHIP_SX128X)
    least = -18;
    most = 13;
#elif (LORA_CHIP != LORA_CHIP_SX127X) && (LORA_PA == LORA_PA_HIGH)
    least = -9;
    most = 22;
#elif (LORA_CHIP != LORA_CHIP_SX127X)
    least = -17;
    most = 14;
#endif

    if (HIGH_BAND)
    {
        least = -18;
        most  = 13;
    }

    air_begin(1U);

    for (int8_t dbm = least; dbm <= most; dbm++)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_power(dbm));
        TEST_ASSERT_EQUAL_INT8(dbm, air_nodes[0].chip.radio.dbm);

#if (LORA_CHIP == LORA_CHIP_SX127X)
        /* 20 dBm needs 120 mA, which is more than the fuse in the chip lets through at first. */
        TEST_ASSERT_EQUAL_HEX8((dbm > 17) ? 0x31U : 0x2BU, air_nodes[0].chip.reg[0x0B]);
        TEST_ASSERT_EQUAL_HEX8((dbm > 17) ? 0x87U : 0x84U, air_nodes[0].chip.reg[0x4D]);
#endif
    }

    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_power((int8_t)(least - 1)));
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_power((int8_t)(most + 1)));
    TEST_ASSERT_EQUAL_INT8(most, air_nodes[0].chip.radio.dbm);
}

/*****************************************************************************************************/
/**
 * @brief The sync word.
 */
static void test_sync_word(void)
{
    air_begin(1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_sync_word(0x34U));
    TEST_ASSERT_EQUAL_HEX8(0x34U, air_nodes[0].chip.radio.sync_word);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_sync_word(0xA7U));
    TEST_ASSERT_EQUAL_HEX8(0xA7U, air_nodes[0].chip.radio.sync_word);
}

/*****************************************************************************************************/
/**
 * @brief An SPI that CubeMX set up in another way is refused.
 */
static void test_spi_settings(void)
{
    const SPI_InitTypeDef good = air_nodes[0].spi.Init;
    SPI_InitTypeDef *init = &air_nodes[0].spi.Init;

    air_on(0U);

    init->Mode = SPI_MODE_SLAVE;
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_init(&air_nodes[0].spi, 1U));
    *init = good;
    init->Direction = SPI_DIRECTION_1LINE;
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_init(&air_nodes[0].spi, 1U));
    *init = good;
    init->DataSize = SPI_DATASIZE_4BIT;
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_init(&air_nodes[0].spi, 1U));
    *init = good;
    init->CLKPolarity = SPI_POLARITY_HIGH;
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_init(&air_nodes[0].spi, 1U));
    *init = good;
    init->CLKPhase = SPI_PHASE_2EDGE;
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_init(&air_nodes[0].spi, 1U));
    TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[0].chip.commands);
    *init = good;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_init(&air_nodes[0].spi, 1U));
}

/*****************************************************************************************************/
/**
 * @brief Nothing works before lora_init(), nor after one that failed.
 */
static void test_not_ready(void)
{
    lora_message_t message;

    air_on(0U);

    for (uint8_t i = 0U; i < 2U; i++)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_frequency(LORA_FREQUENCY));
        TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_power(LORA_POWER));
        TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_range(LORA_RANGE));
        TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_modem(7U, 125000U, 5U));
        TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_sync_word(0x12U));
#if (LORA_USE_KEY != 0)
        TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_key((const uint8_t *)"0123456789abcdef"));
#endif
#if (LORA_USE_NETWORK != 0)
        TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_relay(true));
#endif
        TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_send(20U, "a", 1U));
        TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_receive(&message, HAL_MAX_DELAY));
        TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_send_nb(20U, "a", 1U));
        TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_process());
        TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_sleep());
        TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[0].chip.commands);

        air_nodes[0].chip.dead = (i != 0U) ? CHIP_DEAD_LOW : CHIP_DEAD;
        TEST_ASSERT_EQUAL(LORA_ERR_NO_DEVICE, lora_init(&air_nodes[0].spi, 1U));
    }

    /* And all is well once the chip is there. */
    air_nodes[0].chip.dead = CHIP_ALIVE;
    chip_power_on(&air_nodes[0].chip);
    air_begin(1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
}

/*****************************************************************************************************/
/**
 * @brief The chip is another one than lora_config.h says, or lacks its clock.
 */
static void test_other_chip(void)
{
#if (LORA_CHIP == LORA_CHIP_SX127X)
    air_nodes[0].chip.version = 0x24U;
    chip_power_on(&air_nodes[0].chip);
    air_on(0U);
    TEST_ASSERT_EQUAL(LORA_ERR_NO_DEVICE, lora_init(&air_nodes[0].spi, 1U));

    /* An SX1272 has other registers, and none for 62.5 kHz. */
    air_nodes[0].chip.version = 0x22U;
    chip_power_on(&air_nodes[0].chip);
    air_begin(1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_frequency(868000000U));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_modem(12U, 125000U, 7U));
    (void)radio_is(12U, 125000U, 7U);
    TEST_ASSERT_EQUAL_HEX8(0x04U, air_nodes[0].chip.reg[0x1E] & 0x04U);
    TEST_ASSERT_EQUAL_HEX8((LORA_TCXO_MV != 0) ? 0x19U : 0x09U, air_nodes[0].chip.reg[0x58]);
    TEST_ASSERT_EQUAL(LORA_ERR_UNSUPPORTED, lora_set_modem(9U, 62500U, 5U));
    (void)radio_is(12U, 125000U, 7U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_modem(9U, 500000U, 5U));
    (void)radio_is(9U, 500000U, 5U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_power((LORA_PA == LORA_PA_HIGH) ? 20 : 14));
    TEST_ASSERT_EQUAL_INT8((LORA_PA == LORA_PA_HIGH) ? 20 : 14, air_nodes[0].chip.radio.dbm);
    TEST_ASSERT_EQUAL_HEX8((LORA_PA == LORA_PA_HIGH) ? 0x87U : 0x84U, air_nodes[0].chip.reg[0x5A]);
#elif (LORA_CHIP == LORA_CHIP_LR11XX)
    air_nodes[0].chip.version = 4U;
    chip_power_on(&air_nodes[0].chip);
    air_on(0U);
    TEST_ASSERT_EQUAL(LORA_ERR_NO_DEVICE, lora_init(&air_nodes[0].spi, 1U));

    /* An LR1110 has no 2.4 GHz. The others do. */
    air_nodes[0].chip.version = 1U;
    chip_power_on(&air_nodes[0].chip);

    if (HIGH_BAND)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_UNSUPPORTED, lora_init(&air_nodes[0].spi, 1U));
    }
    else
    {
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_init(&air_nodes[0].spi, 1U));
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_power(10));
        TEST_ASSERT_EQUAL(LORA_ERR_UNSUPPORTED, lora_set_frequency(2450000000U));
        TEST_ASSERT_LESS_THAN_UINT32(200U, distance(LORA_FREQUENCY, air_nodes[0].chip.radio.hz));
        TEST_ASSERT_EQUAL(CHIP_RECEIVE, air_nodes[0].chip.mode);
    }

    air_nodes[0].chip.version = 2U;
    chip_power_on(&air_nodes[0].chip);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_init(&air_nodes[0].spi, 1U));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_power(10));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_frequency(2450000000U));
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_power(14));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_range(LORA_RANGE_FAR));
    TEST_ASSERT_EQUAL(CHIP_RECEIVE, air_nodes[0].chip.mode);
    TEST_ASSERT_EQUAL_UINT32(203125U, air_nodes[0].chip.radio.bandwidth);
#endif

#if (LORA_CHIP == LORA_CHIP_SX126X) || (LORA_CHIP == LORA_CHIP_LLCC68) || \
    (LORA_CHIP == LORA_CHIP_LR11XX)
    /* A module with a TCXO, and none in lora_config.h, or one with another supply. */
    air_nodes[0].chip.version = 0U;
    air_nodes[0].chip.needs_mv = (LORA_TCXO_MV == 1800) ? 3300U : 1800U;
    chip_power_on(&air_nodes[0].chip);
    air_on(0U);
    TEST_ASSERT_EQUAL(LORA_ERR_CRYSTAL, lora_init(&air_nodes[0].spi, 1U));
#endif
}

/*****************************************************************************************************/
/**
 * @brief Asleep, awake, and what is set meanwhile.
 */
static void test_sleep(void)
{
    const chip_t *chip = &air_nodes[0].chip;
    lora_message_t message;
    uint32_t commands = 0U;

    air_begin(1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_sleep());
    TEST_ASSERT_EQUAL(CHIP_SLEEP, chip->mode);
    TEST_ASSERT_EQUAL(LORA_ANTENNA_OFF, air_nodes[0].antenna);

    /* From now on nothing may talk to it: that would wake it. */
    commands = chip->commands;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_sleep());
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_sync_word(0x56U));
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_set_power(100));
    air_run(100000U);
    TEST_ASSERT_EQUAL_UINT32(commands, chip->commands);

    TEST_ASSERT_EQUAL(LORA_ERR_TIMEOUT, lora_receive(&message, 0U));
    TEST_ASSERT_EQUAL(CHIP_RECEIVE, chip->mode);
    TEST_ASSERT_EQUAL_HEX8(0x56U, chip->radio.sync_word);
    TEST_ASSERT_EQUAL(LORA_ANTENNA_RECEIVE, air_nodes[0].antenna);

    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_sleep());
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "up", 2U));
    TEST_ASSERT_EQUAL_UINT32(1U, air_count);
    TEST_ASSERT_EQUAL(CHIP_RECEIVE, chip->mode);
}

/*****************************************************************************************************/
/**
 * @brief The strength of a packet comes out as it went in, below the noise too.
 */
static void test_strength(void)
{
    static const int16_t strengths[] = { -30, -57, -80, -100, -109, -115, -121, 0 };
    /* Each kind of chip that has its own scale. */
    static const uint8_t versions[] = { 0U, (LORA_CHIP == LORA_CHIP_SX127X) ? 0x22U : 0U, 0U };
    const lora_message_t *message = NULL;

    for (uint8_t round = 0U; (round == 0U) || (versions[round] != 0U); round++)
    {
        air_start();
        air_nodes[1].chip.version = versions[round];
        chip_power_on(&air_nodes[1].chip);
        air_begin(2U);

        for (uint8_t i = 0U; strengths[i] != 0; i++)
        {
            air_link(0U, 1U, strengths[i]);
            TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "x", 1U));
            air_run(100U);
            TEST_ASSERT_EQUAL_UINT32(i + 1U, air_nodes[1].got_count);
            message = &air_nodes[1].got[i];

            /* An SX127x counts in steps of 16/15 dB. */
            TEST_ASSERT_INT16_WITHIN(1, strengths[i], message->rssi);
            TEST_ASSERT_EQUAL_INT8((strengths[i] > -110) ? 9 : (strengths[i] + 110), message->snr);
            TEST_ASSERT_INT16_WITHIN(1, strengths[i], air_nodes[1].lora.data.rssi);
            TEST_ASSERT_EQUAL_INT8(message->snr, air_nodes[1].lora.data.snr);
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Many packets one after another, of all lengths: the buffer of the chip goes round.
 */
static void test_lengths(void)
{
    uint8_t data[LORA_DATA_MAX];
    const lora_message_t *message = NULL;

    air_begin(2U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_range(LORA_RANGE_FAST));
    air_on(1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_range(LORA_RANGE_FAST));
    air_on(0U);

    for (uint32_t i = 0U; i < sizeof(data); i++)
    {
        data[i] = (uint8_t)((i * 7U) + 1U);
    }

    for (uint32_t len = 1U; len <= LORA_DATA_MAX; len += (len < 12U) ? 1U : 13U)
    {
        air_nodes[1].got_count = 0U;
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, data, (uint8_t)len));
        air_run(50U);
        message = &air_nodes[1].got[0];
        TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);
        TEST_ASSERT_EQUAL_UINT8(len, message->len);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(data, message->data, len);
        TEST_ASSERT_EQUAL_HEX8(0U, message->data[len]);
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, data, LORA_DATA_MAX));

#if (LORA_DATA_MAX < 255U)
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_send(LORA_ALL, data, LORA_DATA_MAX + 1U));
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_send_nb(LORA_ALL, data, LORA_DATA_MAX + 1U));
#endif
}

/*****************************************************************************************************/
/**
 * @brief The time on the air is counted, and the antenna follows the radio.
 */
static void test_air_ms(void)
{
    air_begin(2U);
    TEST_ASSERT_EQUAL_UINT32(0U, lora.data.air_ms);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(LORA_ALL, "abc", 3U));

    while (lora_process() == LORA_ERR_BUSY)
    {
        TEST_ASSERT_EQUAL((air_nodes[0].chip.mode == CHIP_SEND) ? LORA_ANTENNA_SEND :
                          ((air_nodes[0].chip.events & CHIP_SENT) != 0U) ? LORA_ANTENNA_SEND :
                          LORA_ANTENNA_RECEIVE, air_nodes[0].antenna);
        osal_pause();
    }

    TEST_ASSERT_EQUAL(LORA_ANTENNA_RECEIVE, air_nodes[0].antenna);
    TEST_ASSERT_EQUAL_UINT32(lora_air_time_ms(3U), lora.data.air_ms);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "abc", 3U));
    TEST_ASSERT_EQUAL_UINT32(2U * lora_air_time_ms(3U), lora.data.air_ms);
}

/*****************************************************************************************************/
/**
 * @brief lora_receive() waits as long as it is told, and no longer.
 */
static void test_receive_wait(void)
{
    lora_message_t message;
    uint32_t start = 0U;

    memset(&message, 0x55, sizeof(message));
    air_begin(1U);
    air_pauses = 0U;
    start = HAL_GetTick();
    TEST_ASSERT_EQUAL(LORA_ERR_TIMEOUT, lora_receive(&message, 0U));
    TEST_ASSERT_LESS_THAN_UINT32(2U, HAL_GetTick() - start);
    TEST_ASSERT_EQUAL_UINT32(0U, air_pauses);

    /* All clocks begin a moment before they start again from 0. */
    start = HAL_GetTick();
    TEST_ASSERT_EQUAL(LORA_ERR_TIMEOUT, lora_receive(&message, 30000U));
    TEST_ASSERT_UINT32_WITHIN(20U, 30000U, HAL_GetTick() - start);
    TEST_ASSERT_GREATER_THAN_UINT32(20000U, air_pauses);
    TEST_ASSERT_EQUAL_HEX8(0x55U, message.len);
}

/*****************************************************************************************************/
/**
 * @brief Two nodes that start at the same moment do not have the same random numbers.
 */
static void test_random(void)
{
    uint32_t seen[8] = { 0U };
    uint32_t noise = 0U;
    uint16_t first = 0U;

    air_begin(2U);
    first = lora.priv.job.id;
    air_on(1U);
    TEST_ASSERT_NOT_EQUAL(first, lora.priv.job.id);

    for (uint32_t i = 0U; i < 8000U; i++)
    {
        uint32_t number = lora_random(8U);

        TEST_ASSERT_LESS_THAN_UINT32(8U, number);
        seen[number]++;
    }

    for (uint8_t i = 0U; i < 8U; i++)
    {
        TEST_ASSERT_UINT32_WITHIN(150U, 1000U, seen[i]);
    }

    TEST_ASSERT_EQUAL_UINT32(0U, lora_random(0U));
    TEST_ASSERT_EQUAL_UINT32(0U, lora_random(1U));

    /* Nor does one that starts twice at the same time. It has them from the noise on the air. */
    air_on(0U);
    air_now = 9000000U;
    chip_power_on(&air_nodes[0].chip);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_init(&air_nodes[0].spi, NODE(0U)));
    noise = lora.priv.noise;
    air_now = 9000000U;
    chip_power_on(&air_nodes[0].chip);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_init(&air_nodes[0].spi, NODE(0U)));
    TEST_ASSERT_NOT_EQUAL(noise, lora.priv.noise);
}

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief The chip is set up and used as its datasheet says.
 */
void test_chip(void)
{
    RUN_TEST(test_init);
#if (LORA_CHIP == LORA_CHIP_SX127X) && !defined(LORA_RESET_PORT)
    RUN_TEST(test_left_over);
#endif
    RUN_TEST(test_range);
    RUN_TEST(test_modem);
    RUN_TEST(test_air_time);
    RUN_TEST(test_frequency);
    RUN_TEST(test_power);
    RUN_TEST(test_sync_word);
    RUN_TEST(test_spi_settings);
    RUN_TEST(test_not_ready);
    RUN_TEST(test_other_chip);
    RUN_TEST(test_sleep);
    RUN_TEST(test_strength);
    RUN_TEST(test_lengths);
    RUN_TEST(test_air_ms);
    RUN_TEST(test_receive_wait);
    RUN_TEST(test_random);
}
