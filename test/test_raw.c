/**
 * @file        test_raw.c
 * @brief       Without the network: bytes go out and come in as they are.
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

#if (LORA_USE_NETWORK == 0)

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief What is sent is on the air, and nothing else.
 */
static void test_as_it_is(void)
{
    static const uint8_t data[] = { 0x00U, 0xFFU, 0x55U, 0x01U };
    const lora_message_t *message = &air_nodes[1].got[0];

    air_begin(3U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, data, sizeof(data)));
    air_run(20000U);
    TEST_ASSERT_EQUAL_UINT32(1U, air_count);
    TEST_ASSERT_EQUAL_UINT8(sizeof(data), air_packets[0].len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, air_packets[0].data, sizeof(data));
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[2].got_count);
    TEST_ASSERT_EQUAL_UINT8(LORA_ALL, message->from);
    TEST_ASSERT_EQUAL_UINT8(LORA_ALL, message->to);
    TEST_ASSERT_EQUAL_UINT8(0U, message->hops);
    TEST_ASSERT_EQUAL_UINT8(sizeof(data), message->len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, message->data, sizeof(data));

    /* An empty packet is none. */
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_send(LORA_ALL, NULL, 0U));
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_send_nb(LORA_ALL, NULL, 0U));
    (void)air_send(0U, data, 0U);
    air_run(100U);
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);

    /* The number of the node means nothing here. */
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(0U), data, sizeof(data)));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_init(&air_nodes[0].spi, LORA_ALL));
}

/*****************************************************************************************************/
/**
 * @brief Another sync word, and they do not hear each other.
 */
static void test_words(void)
{
    air_begin(2U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_sync_word(0x34U));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "x", 1U));
    air_run(100U);
    TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[1].got_count);
    air_on(1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_sync_word(0x34U));
    air_on(0U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "x", 1U));
    air_run(100U);
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);
}

/*****************************************************************************************************/
/**
 * @brief With a full inbox the oldest ones stay.
 */
static void test_full(void)
{
    air_begin(2U);
    air_nodes[1].app = NULL;

    for (uint8_t i = 0U; i < (LORA_INBOX + 3U); i++)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, &i, 1U));
        air_on(1U);
        (void)lora_process();
        air_on(0U);
    }

    air_on(1U);
    air_receive();
    TEST_ASSERT_EQUAL_UINT32(LORA_INBOX, air_nodes[1].got_count);

    for (uint8_t i = 0U; i < LORA_INBOX; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(i, air_nodes[1].got[i].data[0]);
    }
}

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Without the network.
 */
void test_raw(void)
{
    RUN_TEST(test_as_it_is);
    RUN_TEST(test_words);
    RUN_TEST(test_full);
}

#else

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Nothing: this build has the network.
 */
void test_raw(void)
{
}

#endif /* LORA_USE_NETWORK */
