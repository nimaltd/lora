/**
 * @file        test_air.c
 * @brief       When a node sends: never into what others say.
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
 * Global variables
 * ****************************************************************************************************
*/

/* What ask() is to hear, and how often it heard that its message is on its way, and its end. */
static lora_err_t expected;
static uint32_t   busy;
static uint32_t   told;

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static void send_foreign(uint8_t place, uint8_t len);
static void talk(void);
static void ask(void);
static void lose_chip(void);

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief A device of somebody else sends a packet.
 *
 * @param[in] place  The node whose antenna it has.
 * @param[in] len    The bytes of the packet.
 */
static void send_foreign(uint8_t place, uint8_t len)
{
    uint8_t data[255];

    /* Not of this network, whatever number that has. */
    memset(data, (uint8_t)~LORA_NETWORK, sizeof(data));
    (void)air_send(place, data, len);
}

/*****************************************************************************************************/
/**
 * @brief An app that sends all the time, and never looks whether somebody else does.
 */
static void talk(void)
{
    static uint64_t end;

    if ((air_now >= end) || (air_count == 0U))
    {
        send_foreign(air_node, 200U);
        end = air_packets[air_count - 1U].end;
    }
}

/*****************************************************************************************************/
/**
 * @brief Whenever a message is to go while somebody sends, it waits for the end of that.
 */
static void test_free_air(void)
{
    uint32_t air_ms = 0U;
    uint32_t foreign = 0U;

    air_begin(1U);
    air_nodes[1].chip.radio = air_nodes[0].chip.radio;
    air_ms = (uint32_t)(air_time_us(&air_nodes[1].chip.radio, 255U) / 1000.0);

    for (uint32_t i = 0U; i < 40U; i++)
    {
        foreign = air_count;
        send_foreign(1U, 255U);
        air_run((air_ms * i) / 40U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "me", 2U));
        TEST_ASSERT_EQUAL_UINT32(foreign + 2U, air_count);
        TEST_ASSERT_GREATER_THAN_UINT64(air_packets[foreign].end, air_packets[foreign + 1U].start);
    }
}

/*****************************************************************************************************/
/**
 * @brief Where there is noise all the time, messages go out all the same.
 */
static void test_noise(void)
{
    air_begin(2U);
    air_nodes[0].chip.noisy = true;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "me", 2U));
    TEST_ASSERT_EQUAL_UINT32(21U, air_nodes[0].chip.checks);
    air_run(100U);
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);

    /* It looks as often for the next one. */
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "me", 2U));
    TEST_ASSERT_EQUAL_UINT32(42U, air_nodes[0].chip.checks);
}

/*****************************************************************************************************/
/**
 * @brief A packet that broke on its way holds nobody up after its end.
 */
static void test_after_broken(void)
{
    uint32_t start = 0U;

    air_begin(1U);
    air_nodes[1].chip.radio = air_nodes[0].chip.radio;
    air_nodes[2].chip.radio = air_nodes[0].chip.radio;
    send_foreign(1U, 60U);

    /* Node 0 has its header, then somebody speaks into it. */
    while (air_now < (air_packets[0].end + 2000U))
    {
        if ((air_count == 1U) && (air_now > ((air_packets[0].start + air_packets[0].end) / 2U)))
        {
            send_foreign(2U, 1U);
        }

        (void)lora_process();
        air_run(1U);
    }

    TEST_ASSERT_EQUAL_UINT32(2U, air_count);
    TEST_ASSERT_TRUE(air_packets[1].end < air_packets[0].end);
    start = HAL_GetTick();
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "me", 2U));
    TEST_ASSERT_LESS_THAN_UINT32((2U * lora_window_ms()) + lora_air_time_ms(2U) + 20U,
                                 HAL_GetTick() - start);
}

/*****************************************************************************************************/
/**
 * @brief A packet that fades away after its header does not hold a message up for ever.
 */
static void test_faded(void)
{
    uint32_t start = 0U;
    uint32_t longest = 0U;

    air_begin(1U);
    longest = (uint32_t)(air_time_us(&air_nodes[0].chip.radio, 255U) / 1000.0);
    air_nodes[0].chip.events |= CHIP_HEADER;
    TEST_ASSERT_EQUAL(LORA_ERR_TIMEOUT, lora_receive(&air_nodes[0].got[0], 0U));
    start = HAL_GetTick();
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "me", 2U));

    /* As long as the longest packet that can come, and its own time. */
    TEST_ASSERT_UINT32_WITHIN(20U + lora_window_ms(), longest + lora_air_time_ms(2U),
                              HAL_GetTick() - start);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "me", 2U));
}

/*****************************************************************************************************/
/**
 * @brief Noise that looks like a preamble all the time does not hold a message up for ever.
 */
static void test_false_start(void)
{
    uint32_t start = 0U;
    uint32_t most = 0U;

    air_begin(2U);
    air_nodes[0].chip.hears   = true;
    air_nodes[0].chip.events |= CHIP_PREAMBLE;
    TEST_ASSERT_EQUAL(LORA_ERR_TIMEOUT, lora_receive(&air_nodes[0].got[0], 0U));
    start = HAL_GetTick();
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "me", 2U));

    /* 21 symbols, and its own time. */
    most = 10U + lora_air_time_ms(2U) +
           (uint32_t)((21.0 + 5.0) * air_symbol_us(&air_nodes[0].chip.radio) / 1000.0);
    TEST_ASSERT_UINT32_WITHIN(60U, most, HAL_GetTick() - start);
    air_run(100U);
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);
}

/*****************************************************************************************************/
/**
 * @brief A message that comes just when this node wants to send is not lost.
 */
static void test_not_missed(void)
{
    double symbol = 0.0;
    uint32_t foreign = 0U;

    air_begin(3U);
    symbol = air_symbol_us(&air_nodes[0].chip.radio);

    for (uint32_t i = 0U; i < 20U; i++)
    {
        air_nodes[1].got_count = 0U;
        foreign = air_count;
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(LORA_ALL, "first", 5U));

        while (air_count == foreign)
        {
            (void)lora_process();
            osal_pause();
        }

        /* From when a preamble can be known, to the end of the header. */
        air_run((uint32_t)((symbol * (6.0 + (0.7 * i))) / 1000.0) + 2U);
        air_on(1U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "second", 6U));
        air_receive();
        air_on(0U);
        TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);
        TEST_ASSERT_EQUAL_STRING("first", (const char *)air_nodes[1].got[0].data);
        air_run(LONG_MS / 40U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
    }
}

/*****************************************************************************************************/
/**
 * @brief Somebody sends without end: the call comes back all the same, and later all is well.
 */
static void test_never_free(void)
{
    uint32_t start = 0U;
    lora_err_t err = LORA_ERR_NONE;

    air_begin(2U);
    air_nodes[2].chip.radio = air_nodes[0].chip.radio;
    air_nodes[2].app = talk;
    air_run(10U);
    start = HAL_GetTick();
    err = lora_send(LORA_ALL, "me", 2U);

    /* Where a look at the air takes less than 1 ms, it may just fit between two packets. */
    TEST_ASSERT_TRUE((err == LORA_ERR_TIMEOUT) || (lora_window_ms() < 60U));
    TEST_ASSERT_LESS_THAN_UINT32(22U * lora_packet_ms(255U), HAL_GetTick() - start);
    air_nodes[2].app = NULL;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "me", 2U));
    air_run(100U);
    TEST_ASSERT_EQUAL_STRING("me", (const char *)air_nodes[1].got[air_nodes[1].got_count - 1U].data);
}

/*****************************************************************************************************/
/**
 * @brief Two packets at once are both lost, and nothing of them comes out.
 */
static void test_broken(void)
{
    air_begin(3U);
    air_on(1U);

    /* They do not hear each other, so neither knows. Node 0 hears both. */
    air_link(1U, 2U, 0);
    air_nodes[0].app = air_receive;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(LORA_ALL, "one", 3U));
    air_on(2U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(LORA_ALL, "two", 3U));
    air_on(AIR_NOBODY);
    air_run(20000U);
    TEST_ASSERT_EQUAL_UINT32(2U, air_count);
    TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[0].got_count);

    air_on(2U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "two", 3U));
    air_run(100U);
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[0].got_count);
}

/*****************************************************************************************************/
/**
 * @brief Two who waited for the end of the same packet do not begin at the same moment.
 */
static void test_spread(void)
{
    uint32_t together = 0U;
    uint32_t foreign = 0U;

    air_begin(3U);

    for (uint32_t i = 0U; i < 30U; i++)
    {
        air_nodes[3].chip.radio = air_nodes[0].chip.radio;
        air_nodes[1].got_count = 0U;
        air_nodes[2].got_count = 0U;
        foreign = air_count;
        send_foreign(3U, 40U);
        air_run((uint32_t)((air_packets[foreign].header - air_now) / 1000U) + 3U);
        air_on(1U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(LORA_ALL, "one", 3U));
        air_on(2U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(LORA_ALL, "two", 3U));
        air_on(0U);
        air_run((lora_air_time_ms(40U) * 6U) + 3000U);
        TEST_ASSERT_EQUAL_UINT32(foreign + 3U, air_count);
        together += (air_packets[foreign + 2U].start < air_packets[foreign + 1U].end) ? 1U : 0U;
    }

    /* Of eight places both take the same one in every eighth case, or two next to each other. */
    TEST_ASSERT_LESS_THAN_UINT32(12U, together);
}

/*****************************************************************************************************/
/**
 * @brief Another thread, which sent with lora_send_nb() and asks how that goes. It hears of its own
 *        message only, whatever the call that waits does meanwhile.
 */
static void ask(void)
{
    lora_err_t err = lora_process();

    if (err == LORA_ERR_BUSY)
    {
        busy++;
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, told, "it had ended already");
    }
    else
    {
        told++;
        TEST_ASSERT_EQUAL(expected, err);
        TEST_ASSERT_EQUAL(expected, lora_process());
    }
}

/*****************************************************************************************************/
/**
 * @brief Another thread that finds the message of lora_send() sent, and then the chip gone.
 */
static void lose_chip(void)
{
    (void)lora_process();

    if (lora.priv.job.state == LORA_JOB_NONE)
    {
        air_nodes[0].chip.dead = CHIP_DEAD;

        while (lora_process() == LORA_ERR_NONE)
        {
            osal_pause();
        }

        TEST_ASSERT_EQUAL(LORA_ERR_NO_DEVICE, lora_process());
        told++;
    }
}

/*****************************************************************************************************/
/**
 * @brief Two threads send, one with lora_send_nb() and one with lora_send(). Each hears of its own.
 */
static void test_two_threads(void)
{
    chip_t *chip = &air_nodes[0].chip;

    /* One after the other: the chip does not get the second message out. */
    air_begin(2U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(LORA_ALL, "mine", 4U));
    while (lora_process() == LORA_ERR_BUSY)
    {
        osal_pause();
    }

    chip->deaf = true;
    TEST_ASSERT_EQUAL(LORA_ERR_DEVICE, lora_send(LORA_ALL, "other", 5U));
    chip->deaf = false;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());

    /* The other way round, and now the call that waits finds the first one on its way. */
    chip->deaf = true;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(LORA_ALL, "mine", 4U));
    while (lora.priv.job.state != LORA_JOB_NONE)
    {
        (void)lora_process();
        osal_pause();
    }

    chip->deaf = false;
    busy       = 0U;
    told       = 0U;
    expected   = LORA_ERR_DEVICE;
    air_thread = ask;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "other", 5U));
    TEST_ASSERT_EQUAL_UINT32(0U, busy);
    TEST_ASSERT_GREATER_THAN_UINT32(0U, told);

    /* The new one has an end of its own. */
    expected   = LORA_ERR_NONE;
    told       = 0U;
    air_thread = NULL;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(LORA_ALL, "mine", 4U));
    air_thread = ask;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "other", 5U));
    TEST_ASSERT_GREATER_THAN_UINT32(0U, busy);
    TEST_ASSERT_GREATER_THAN_UINT32(0U, told);
    air_thread = NULL;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
}

#if (LORA_USE_NETWORK != 0)
/*****************************************************************************************************/
/**
 * @brief Nobody answers one thread, while the other one reaches everybody.
 */
static void test_two_threads_no_answer(void)
{
    air_begin(2U);
    busy     = 0U;
    told     = 0U;
    expected = LORA_ERR_NO_ANSWER;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(9U), "mine", 4U));
    air_thread = ask;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "other", 5U));
    TEST_ASSERT_GREATER_THAN_UINT32(0U, busy);
    TEST_ASSERT_GREATER_THAN_UINT32(0U, told);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "other", 5U));
    air_thread = NULL;
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_process());

    /* The other way round. */
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(1U), "mine", 4U));
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send(NODE(9U), "other", 5U));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
}
#endif

/*****************************************************************************************************/
/**
 * @brief The message is out, and another thread finds the chip gone before lora_send() looks.
 */
static void test_sent_and_then_lost(void)
{
    air_begin(2U);
    told       = 0U;
    air_thread = lose_chip;

    /* Now and then lora_send() finds out first, and then there is nothing to see. */
    for (uint32_t i = 0U; (i < 50U) && (told == 0U); i++)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "out", 3U));
    }

    air_thread = NULL;
    TEST_ASSERT_EQUAL_UINT32(1U, told);
    TEST_ASSERT_EQUAL(LORA_ERR_NO_DEVICE, lora_process());
    air_nodes[0].chip.dead = CHIP_ALIVE;
    chip_power_on(&air_nodes[0].chip);
}

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief When a node sends.
 */
void test_air(void)
{
    RUN_TEST(test_free_air);
    RUN_TEST(test_noise);
    RUN_TEST(test_after_broken);
    RUN_TEST(test_faded);
    RUN_TEST(test_false_start);
    RUN_TEST(test_not_missed);
    RUN_TEST(test_never_free);
    RUN_TEST(test_broken);
    RUN_TEST(test_spread);
    RUN_TEST(test_two_threads);
#if (LORA_USE_NETWORK != 0)
    RUN_TEST(test_two_threads_no_answer);
#endif
    RUN_TEST(test_sent_and_then_lost);
}
