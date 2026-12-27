/**
 * @file        test_fault.c
 * @brief       What goes wrong, and how it goes on after that.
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

#include "tests.h"

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static void works(void);

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Node 0 can send to node 1, and gets what that one sends.
 */
static void works(void)
{
    lora_message_t message;
    uint32_t before = 0U;

    air_run(10U);
    before = air_nodes[1].got_count;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "out", 3U));
    air_run(10U);
    TEST_ASSERT_EQUAL_UINT32(before + 1U, air_nodes[1].got_count);
    air_on(1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "in", 2U));
    air_on(0U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_receive(&message, 50U));
    TEST_ASSERT_EQUAL_STRING("in", (const char *)message.data);
    TEST_ASSERT_EQUAL(LORA_ANTENNA_RECEIVE, air_nodes[0].antenna);
}

/*****************************************************************************************************/
/**
 * @brief Any one of the transfers of lora_init() fails: it says so, and works the next time.
 */
static void test_spi_at_init(void)
{
    chip_t *chip = &air_nodes[0].chip;
    uint32_t count = 0U;
    lora_err_t err = LORA_ERR_NONE;
    bool failed = true;

    air_begin(2U);

    while (failed)
    {
        chip->spi_good = count;
        chip->spi_bad  = 1U;
        err    = lora_init(&air_nodes[0].spi, NODE(0U));
        failed = (chip->spi_bad == 0U);
        TEST_ASSERT_EQUAL(failed ? LORA_ERR_SPI : LORA_ERR_NONE, err);
        chip->spi_bad = 0U;
        TEST_ASSERT_EQUAL(failed ? LORA_ERR_INVALID : LORA_ERR_NONE, lora_set_power(LORA_POWER));
        count++;
    }

    TEST_ASSERT_GREATER_THAN_UINT32(15U, count);
    chip->spi_good = 5U;
    chip->spi_bad  = 1U;
    TEST_ASSERT_EQUAL(LORA_ERR_SPI, lora_init(&air_nodes[0].spi, NODE(0U)));
    chip->spi_bad = 0U;
    chip->spi_good = 0U;
    air_begin(2U);
    works();
}

/*****************************************************************************************************/
/**
 * @brief Any one of the transfers while a message goes out fails: the message goes all the same.
 */
static void test_spi_at_send(void)
{
    chip_t *chip = &air_nodes[0].chip;
    uint32_t count = 0U;

    air_begin(2U);

    while ((count < 60U) && (chip->spi_bad == 0U))
    {
        air_nodes[1].got_count = 0U;
        chip->spi_good = count;
        chip->spi_bad  = 1U;
        TEST_ASSERT_EQUAL((LORA_TRIES > 1U) ? LORA_ERR_NONE : LORA_ERR_SPI,
                          lora_send(LORA_ALL, "x", 1U));
        air_run(100U);

        /* Cut off in the middle and sent again at once, it is lost: node 1 still hears the first. */
        TEST_ASSERT_TRUE((air_nodes[1].got_count != 0U) ||
                         ((air_count > 1U) && air_packets[air_count - 2U].cut));
        TEST_ASSERT_EQUAL(CHIP_RECEIVE, chip->mode);
        count++;
    }

    TEST_ASSERT_GREATER_THAN_UINT32(5U, count);
    chip->spi_bad  = 0U;
    chip->spi_good = 0U;
    works();
}

/*****************************************************************************************************/
/**
 * @brief The SPI does not work for a while.
 */
static void test_spi_gone(void)
{
    chip_t *chip = &air_nodes[0].chip;
    lora_message_t message;

    air_begin(2U);
    chip->spi_bad = 0xFFFFFFFFU;
    TEST_ASSERT_EQUAL(LORA_ERR_SPI, lora_send(LORA_ALL, "x", 1U));
    TEST_ASSERT_EQUAL(LORA_ERR_SPI, lora_process());
    TEST_ASSERT_EQUAL(LORA_ERR_SPI, lora_receive(&message, 0U));
    TEST_ASSERT_EQUAL(LORA_ERR_SPI, lora_send(LORA_ALL, "x", 1U));
    chip->spi_bad = 0U;
    TEST_ASSERT_EQUAL(LORA_ERR_TIMEOUT, lora_receive(&message, 12000U));
    works();
}

/*****************************************************************************************************/
/**
 * @brief The chip loses its supply for good, and gets it back later.
 */
static void test_chip_gone(void)
{
    static const chip_death_t deaths[] = { CHIP_DEAD, CHIP_DEAD_HIGH, CHIP_DEAD_LOW, CHIP_ALIVE };
    chip_t *chip = &air_nodes[0].chip;
    lora_message_t message;
    uint32_t start = 0U;
    uint32_t resets = 0U;

    air_begin(2U);

    for (uint8_t i = 0U; deaths[i] != CHIP_ALIVE; i++)
    {
        chip->dead = deaths[i];
        start = HAL_GetTick();
        TEST_ASSERT_EQUAL(LORA_ERR_NO_DEVICE, lora_send(LORA_ALL, "x", 1U));
        TEST_ASSERT_LESS_THAN_UINT32(10000U, HAL_GetTick() - start);
        TEST_ASSERT_EQUAL(LORA_ERR_NO_DEVICE, lora_process());
        TEST_ASSERT_EQUAL(LORA_ERR_NO_DEVICE, lora_receive(&message, 0U));
        resets = chip->resets;
        TEST_ASSERT_EQUAL(LORA_ERR_NO_DEVICE, lora_receive(&message, 25000U));

        /* It tries to get it back now and then, not all the time. */
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(resets + 3U, chip->resets);

        chip->dead = CHIP_ALIVE;
        chip_power_on(chip);
        TEST_ASSERT_EQUAL(LORA_ERR_TIMEOUT, lora_receive(&message, 12000U));
        works();

        /* And while it only listens. */
        chip->dead = deaths[i];
        TEST_ASSERT_EQUAL(LORA_ERR_NO_DEVICE, lora_receive(&message, 6000U));
        chip->dead = CHIP_ALIVE;
        chip_power_on(chip);
        TEST_ASSERT_EQUAL(LORA_ERR_TIMEOUT, lora_receive(&message, 12000U));
        works();
    }
}

/*****************************************************************************************************/
/**
 * @brief The chip loses its supply for a moment while it listens. It looks fine, and hears nothing.
 */
static void test_chip_forgets(void)
{
    lora_message_t message;

    air_begin(2U);
    air_run(300U);
    chip_power_on(&air_nodes[0].chip);
    TEST_ASSERT_EQUAL(LORA_ERR_TIMEOUT, lora_receive(&message, 6000U));
    TEST_ASSERT_EQUAL(CHIP_RECEIVE, air_nodes[0].chip.mode);
    works();

    /* The same while it sends. */
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(LORA_ALL, "long enough", 11U));
    while (air_nodes[0].chip.mode != CHIP_SEND)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_BUSY, lora_process());
        osal_pause();
    }

    chip_power_on(&air_nodes[0].chip);
    while (lora_process() == LORA_ERR_BUSY)
    {
        osal_pause();
    }

    TEST_ASSERT_EQUAL((LORA_TRIES > 1U) ? LORA_ERR_NONE : LORA_ERR_DEVICE, lora_process());
    works();
}

#if (LORA_CHIP != LORA_CHIP_SX127X)
/*****************************************************************************************************/
/**
 * @brief A chip that is busy for long: other threads run meanwhile, and in the end it counts as gone.
 */
static void test_slow_chip(void)
{
    chip_t *chip = &air_nodes[0].chip;
    uint32_t pauses = 0U;
    uint32_t resets = 0U;

    air_begin(2U);
    resets = chip->resets;
    chip->busy = air_now + 95000U;
    pauses = air_pauses;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(90U, air_pauses - pauses);

    /* A short wait is not worth it. */
    chip->busy = air_now + 1000U;
    pauses = air_pauses;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
    TEST_ASSERT_EQUAL_UINT32(pauses, air_pauses);
    TEST_ASSERT_EQUAL_UINT32(resets, chip->resets);

    chip->busy = air_now + 110000U;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
    TEST_ASSERT_EQUAL_UINT32(resets + 1U, chip->resets);
    works();
}

#endif
/*****************************************************************************************************/
/**
 * @brief The chip never says that it is done.
 */
static void test_never_done(void)
{
    air_begin(2U);
    air_nodes[0].chip.deaf = true;
    TEST_ASSERT_EQUAL(LORA_ERR_DEVICE, lora_send(LORA_ALL, "x", 1U));
    TEST_ASSERT_EQUAL(LORA_ERR_DEVICE, lora_process());
    TEST_ASSERT_EQUAL_UINT32(0U, air_count);
    air_nodes[0].chip.deaf = false;
    works();

    /* The look at the air works, the sending does not. */
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(LORA_ALL, "x", 1U));
    while (lora_process() == LORA_ERR_BUSY)
    {
        air_nodes[0].chip.deaf = (air_nodes[0].chip.mode == CHIP_SEND);
        osal_pause();
    }

    TEST_ASSERT_EQUAL(LORA_ERR_DEVICE, lora_process());
    air_nodes[0].chip.deaf = false;
    works();
}

#if (LORA_USE_NETWORK != 0)
/*****************************************************************************************************/
/**
 * @brief The chip of a node fails while it answers. The message comes again, and is answered then.
 */
static void test_answer_fails(void)
{
    chip_t *chip = &air_nodes[1].chip;
    uint32_t resets = 0U;
    uint32_t start = 0U;

    air_begin(2U);
    resets = chip->resets;
    air_nodes[0].app = air_receive;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(1U), "x", 1U));
    air_on(1U);
    air_nodes[1].app = NULL;

    while (air_nodes[1].got_count == 0U)
    {
        air_receive();
        osal_pause();
    }

    /* It looks at the air for ever. */
    chip->deaf = true;
    air_nodes[1].app = air_receive;
    start = HAL_GetTick();

    while ((HAL_GetTick() - start) < (LORA_LOOP_MS + 1000U))
    {
        (void)lora_process();
        osal_pause();
    }

    chip->deaf = false;
#if defined(LORA_RESET_PORT)
    TEST_ASSERT_GREATER_THAN_UINT32(resets, chip->resets);
#else
    (void)resets;
#endif
    air_on(0U);

    while (lora_process() == LORA_ERR_BUSY)
    {
        osal_pause();
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);
}
#endif

/*****************************************************************************************************/
/**
 * @brief The RTOS cannot make or give a mutex.
 */
static void test_mutex(void)
{
    lora_message_t message;

    air_on(0U);
    air_create_err = OSAL_ERR_MUTEX;
    TEST_ASSERT_EQUAL(LORA_ERR_MUTEX, lora_init(&air_nodes[0].spi, NODE(0U)));
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_process());
    air_create_err = OSAL_ERR_NONE;

    air_begin(2U);
    air_lock_err = OSAL_ERR_MUTEX;
    TEST_ASSERT_EQUAL(LORA_ERR_MUTEX, lora_set_frequency(LORA_FREQUENCY));
    TEST_ASSERT_EQUAL(LORA_ERR_MUTEX, lora_set_power(LORA_POWER));
    TEST_ASSERT_EQUAL(LORA_ERR_MUTEX, lora_set_range(LORA_RANGE));
    TEST_ASSERT_EQUAL(LORA_ERR_MUTEX, lora_set_modem(7U, 125000U, 5U));
    TEST_ASSERT_EQUAL(LORA_ERR_MUTEX, lora_set_sync_word(0x12U));
#if (LORA_USE_KEY != 0)
    TEST_ASSERT_EQUAL(LORA_ERR_MUTEX, lora_set_key((const uint8_t *)"0123456789abcdef"));
#endif
#if (LORA_USE_NETWORK != 0)
    TEST_ASSERT_EQUAL(LORA_ERR_MUTEX, lora_set_relay(false));
#endif
    TEST_ASSERT_EQUAL(LORA_ERR_MUTEX, lora_receive(&message, HAL_MAX_DELAY));
    TEST_ASSERT_EQUAL(LORA_ERR_MUTEX, lora_process());
    TEST_ASSERT_EQUAL(LORA_ERR_MUTEX, lora_sleep());

    /* The first one of the two, then the second one. */
    for (uint32_t i = 0U; i < 2U; i++)
    {
        air_lock_after = i;
        TEST_ASSERT_EQUAL(LORA_ERR_MUTEX, lora_send(LORA_ALL, "x", 1U));
        air_lock_after = i;
        TEST_ASSERT_EQUAL(LORA_ERR_MUTEX, lora_send_nb(LORA_ALL, "x", 1U));
    }

    air_lock_err = OSAL_ERR_NONE;
    works();

    /* Another thread is in lora_send(). */
    lora.priv.sender.unused = 1U;
    TEST_ASSERT_EQUAL(LORA_ERR_BUSY, lora_send_nb(LORA_ALL, "x", 1U));
    lora.priv.sender.unused = 0U;
    works();
}

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief What goes wrong, and how it goes on after that.
 */
void test_fault(void)
{
    RUN_TEST(test_spi_at_init);
    RUN_TEST(test_spi_at_send);
    RUN_TEST(test_spi_gone);
    RUN_TEST(test_chip_gone);
    RUN_TEST(test_chip_forgets);
#if (LORA_CHIP != LORA_CHIP_SX127X)
    RUN_TEST(test_slow_chip);
#endif
    RUN_TEST(test_never_done);
#if (LORA_USE_NETWORK != 0)
    RUN_TEST(test_answer_fails);
#endif
    RUN_TEST(test_mutex);
}
