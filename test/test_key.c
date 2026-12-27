/**
 * @file        test_key.c
 * @brief       The key: what is hidden, what is proven, and what a recorder can do.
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

#if (LORA_USE_KEY != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define DATA                    0x04U
#define ACK                     0x05U
#define HELLO                   0x06U

/** What is asked of a new session: the message, the session, the message again, the answer. */
#define FIRST                   4U

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

static const uint8_t other_key[LORA_KEY_SIZE + 1U] = "another 16 bytes";

/* The node that hears nothing now. */
static uint8_t deaf_node;

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static uint8_t  type_of(uint32_t index);
static uint32_t count_of(uint8_t type, uint32_t first);
static bool     but_deaf(const air_packet_t *packet, uint8_t node);
static bool     holds(const uint8_t *data, uint32_t len, const char *text);
static void     attack(const uint8_t *data, uint8_t len);
static void     again(uint32_t index);
static void     start_again(uint8_t place);
static void     forget(void);

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief What a packet is.
 *
 * @param[in] index  The packet.
 * @return DATA, ACK or HELLO.
 */
static uint8_t type_of(uint32_t index)
{
    return air_packets[index].data[LORA_AT_FLAGS] & 0x07U;
}

/*****************************************************************************************************/
/**
 * @brief Count the packets of a kind.
 *
 * @param[in] type   The kind.
 * @param[in] first  The first one to count.
 * @return How many.
 */
static uint32_t count_of(uint8_t type, uint32_t first)
{
    uint32_t count = 0U;

    for (uint32_t i = first; i < air_count; i++)
    {
        count += (type_of(i) == type) ? 1U : 0U;
    }

    return count;
}

/*****************************************************************************************************/
/**
 * @brief All but deaf_node hear all.
 *
 * @param[in] packet  A packet.
 * @param[in] node    Who would get it.
 * @return false for deaf_node.
 */
static bool but_deaf(const air_packet_t *packet, uint8_t node)
{
    (void)packet;

    return node != deaf_node;
}

/*****************************************************************************************************/
/**
 * @brief Is a text somewhere in the data?
 *
 * @param[in] data  The data.
 * @param[in] len   Its bytes.
 * @param[in] text  The text.
 * @return true if so.
 */
static bool holds(const uint8_t *data, uint32_t len, const char *text)
{
    bool found = false;

    for (uint32_t i = 0U; (i + strlen(text)) <= len; i++)
    {
        found = found || (memcmp(&data[i], text, strlen(text)) == 0);
    }

    return found;
}

/*****************************************************************************************************/
/**
 * @brief Somebody without the key sends a packet, while all go on.
 *
 * @param[in] data  The packet.
 * @param[in] len   Its bytes.
 */
static void attack(const uint8_t *data, uint8_t len)
{
    air_nodes[3].chip.radio = air_nodes[0].chip.radio;
    (void)air_send(3U, data, len);

    for (uint32_t i = 0U; i < (lora_packet_ms(len) + 10U); i++)
    {
        (void)lora_process();
        air_run(1U);
    }
}

/*****************************************************************************************************/
/**
 * @brief Somebody recorded a packet, and sends it again.
 *
 * @param[in] index  The packet.
 */
static void again(uint32_t index)
{
    uint8_t data[256];

    memcpy(data, air_packets[index].data, sizeof(data));
    attack(data, air_packets[index].len);
}

/*****************************************************************************************************/
/**
 * @brief A node loses its supply and starts again.
 *
 * @param[in] place  The node.
 */
static void start_again(uint8_t place)
{
    static const uint8_t key[LORA_KEY_SIZE + 1U] = "sixteen letters!";
    uint8_t before = air_node;

    air_on(place);
    memset(&lora, 0xA5, sizeof(lora));
    memset(&lora.priv.mutex, 0, sizeof(lora.priv.mutex));
    memset(&lora.priv.sender, 0, sizeof(lora.priv.sender));
    chip_power_on(&air_nodes[place].chip);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_init(&air_nodes[place].spi, NODE(place)));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_key(key));
    air_on(before);
}

/*****************************************************************************************************/
/**
 * @brief An app that forgets all other nodes, all the time.
 */
static void forget(void)
{
    memset(lora.priv.peers, 0, sizeof(lora.priv.peers));
    air_receive();
}

/*****************************************************************************************************/
/**
 * @brief AES as FIPS 197 and SP 800-38A have it.
 */
static void test_aes(void)
{
    static const uint8_t key_1[] = { 0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
                                     0x08U, 0x09U, 0x0AU, 0x0BU, 0x0CU, 0x0DU, 0x0EU, 0x0FU };
    static const uint8_t out_1[] = { 0x69U, 0xC4U, 0xE0U, 0xD8U, 0x6AU, 0x7BU, 0x04U, 0x30U,
                                     0xD8U, 0xCDU, 0xB7U, 0x80U, 0x70U, 0xB4U, 0xC5U, 0x5AU };
    static const uint8_t key_2[] = { 0x2BU, 0x7EU, 0x15U, 0x16U, 0x28U, 0xAEU, 0xD2U, 0xA6U,
                                     0xABU, 0xF7U, 0x15U, 0x88U, 0x09U, 0xCFU, 0x4FU, 0x3CU };
    static const uint8_t out_2[] = { 0x3AU, 0xD7U, 0x7BU, 0xB4U, 0x0DU, 0x7AU, 0x36U, 0x60U,
                                     0xA8U, 0x9EU, 0xCAU, 0xF3U, 0x24U, 0x66U, 0xEFU, 0x97U };
    uint8_t block_1[] = { 0x00U, 0x11U, 0x22U, 0x33U, 0x44U, 0x55U, 0x66U, 0x77U,
                          0x88U, 0x99U, 0xAAU, 0xBBU, 0xCCU, 0xDDU, 0xEEU, 0xFFU };
    uint8_t block_2[] = { 0x6BU, 0xC1U, 0xBEU, 0xE2U, 0x2EU, 0x40U, 0x9FU, 0x96U,
                          0xE9U, 0x3DU, 0x7EU, 0x11U, 0x73U, 0x93U, 0x17U, 0x2AU };

    lora_aes(key_1, block_1);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(out_1, block_1, 16U);
    lora_aes(key_2, block_2);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(out_2, block_2, 16U);
}

/*****************************************************************************************************/
/**
 * @brief AES 1000 times over the same block, which uses all of its table. The result is OpenSSL's.
 */
static void test_aes_table(void)
{
    static const uint8_t key[] = { 0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
                                   0x08U, 0x09U, 0x0AU, 0x0BU, 0x0CU, 0x0DU, 0x0EU, 0x0FU };
    static const uint8_t out[] = { 0x1FU, 0xD0U, 0x9AU, 0xE8U, 0x7CU, 0x72U, 0x58U, 0x99U,
                                   0x0CU, 0xC5U, 0x61U, 0x56U, 0x46U, 0x0FU, 0xF2U, 0x06U };
    uint8_t block[16] = { 0U };

    for (uint32_t i = 0U; i < 1000U; i++)
    {
        lora_aes(key, block);
    }

    TEST_ASSERT_EQUAL_HEX8_ARRAY(out, block, 16U);
}

/*****************************************************************************************************/
/**
 * @brief A packet on the air, byte by byte, made with OpenSSL.
 *
 * Two nodes with the same mistake understand each other. Nodes with an older version do not, and a
 * tag over a part of the message only would go unseen.
 */
static void test_sealed(void)
{
    static const uint8_t key[] = { 0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
                                   0x08U, 0x09U, 0x0AU, 0x0BU, 0x0CU, 0x0DU, 0x0EU, 0x0FU };
    static const uint8_t out[] = { 0x34U, 0xF5U, 0x02U, 0x01U, 0xCDU, 0xABU, 0x12U, 0x99U,
                                   0x30U, 0xB0U, 0xD3U, 0x1BU, 0x6DU, 0xE7U, 0x15U, 0x4EU,
                                   0x64U, 0x10U, 0x35U, 0xF0U, 0xDCU, 0x09U, 0x7CU, 0x17U,
                                   0x9CU, 0xE5U, 0x27U, 0xA8U, 0xF8U, 0x8BU, 0xE5U, 0x79U,
                                   0x8DU, 0xBCU, 0xE9U, 0x55U, 0xE5U, 0x15U, 0xC5U, 0xE8U,
                                   0x66U, 0x83U, 0x59U, 0xBAU, 0x36U, 0x97U, 0x00U, 0xBDU,
                                   0x98U, 0xF0U, 0x32U, 0xCCU, 0x96U, 0x0BU, 0xD1U };
    uint8_t frame[LORA_HEADER_SIZE + 40U + LORA_TAG_SIZE] = { 0x34U, 0xF5U, 0x02U, 0x01U,
                                                              0xCDU, 0xABU, 0x12U };
    uint8_t len = 0U;

    air_begin(1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_key(key));

    /* Three blocks, the last one not full. */
    for (uint8_t i = 0U; i < 40U; i++)
    {
        frame[LORA_HEADER_SIZE + i] = (uint8_t)(0x40U + i);
    }

    len = lora_seal(frame, LORA_HEADER_SIZE + 40U, 0x87654321U);
    TEST_ASSERT_EQUAL_UINT8(sizeof(out), len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(out, frame, sizeof(out));

    TEST_ASSERT_TRUE(lora_open(frame, &len, 0x87654321U));
    TEST_ASSERT_EQUAL_UINT8(LORA_HEADER_SIZE + 40U, len);
    TEST_ASSERT_EQUAL_HEX8(0x40U, frame[LORA_HEADER_SIZE]);
    TEST_ASSERT_EQUAL_HEX8(0x67U, frame[LORA_HEADER_SIZE + 39U]);

    /* Too short for a tag, so nothing proves who sent it. */
    len = LORA_HEADER_SIZE + LORA_TAG_SIZE - 1U;
    TEST_ASSERT_FALSE(lora_open(frame, &len, 0x87654321U));
}

/*****************************************************************************************************/
/**
 * @brief Without lora_set_key() nothing goes out or comes in.
 */
static void test_no_key(void)
{
    lora_message_t message;

    air_begin(2U);
    air_on(2U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_init(&air_nodes[2].spi, NODE(2U)));
    TEST_ASSERT_EQUAL(LORA_ERR_KEY, lora_send(NODE(1U), "x", 1U));
    TEST_ASSERT_EQUAL(LORA_ERR_KEY, lora_send_nb(LORA_ALL, "x", 1U));
    TEST_ASSERT_EQUAL(LORA_ERR_KEY, lora_receive(&message, 0U));
    TEST_ASSERT_EQUAL(LORA_ERR_KEY, lora_receive(&message, HAL_MAX_DELAY));
    TEST_ASSERT_EQUAL_UINT32(0U, air_count);
    air_nodes[2].app = air_receive;
    air_on(0U);
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send(NODE(2U), "x", 1U));
    TEST_ASSERT_EQUAL_UINT32(LORA_TRIES, air_count);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "x", 1U));
    TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[2].got_count);
}

/*****************************************************************************************************/
/**
 * @brief The first message makes a session, the others use it. Nobody can read them.
 */
static void test_hidden(void)
{
    static const char text[] = "a secret of more than one block";

    air_begin(2U);

    for (uint32_t i = 0U; i < 5U; i++)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), text, sizeof(text) - 1U));
        TEST_ASSERT_EQUAL_STRING(text, (const char *)air_nodes[1].got[i].data);
        TEST_ASSERT_EQUAL_UINT32(FIRST + (2U * i), air_count);
    }

    TEST_ASSERT_EQUAL_HEX8(DATA, type_of(0U));
    TEST_ASSERT_EQUAL_HEX8(HELLO, type_of(1U));
    TEST_ASSERT_EQUAL_HEX8(DATA, type_of(2U));
    TEST_ASSERT_EQUAL_HEX8(ACK, type_of(3U));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, text, sizeof(text) - 1U));

    for (uint32_t i = 0U; i < air_count; i++)
    {
        const air_packet_t *packet = &air_packets[i];

        TEST_ASSERT_FALSE(holds(packet->data, packet->len, "secr"));
        TEST_ASSERT_FALSE(holds(packet->data, packet->len, "bloc"));

        /* The same text looks different each time. */
        for (uint32_t j = 0U; j < i; j++)
        {
            if ((air_packets[j].len == packet->len) &&
                (packet->len > (LORA_HEADER_SIZE + LORA_TAG_SIZE)))
            {
                TEST_ASSERT_TRUE(memcmp(&air_packets[j].data[LORA_AT_DATA],
                                        &packet->data[LORA_AT_DATA], 12U) != 0);
            }
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Another key: neither of the two gets anything from the other one.
 */
static void test_wrong_key(void)
{
    air_begin(3U);
    air_on(1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_key(other_key));
    air_nodes[0].app = air_receive;
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send(NODE(0U), "x", 1U));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "x", 1U));
    air_run(100U);
    air_on(0U);
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send(NODE(1U), "x", 1U));
    TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[0].got_count);
    TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[1].got_count);
    TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[2].got_count);

    /* And with the same new one all is well, though both had others before. */
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "x", 1U));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_key(other_key));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "x", 1U));
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send(NODE(2U), "x", 1U));
}

/*****************************************************************************************************/
/**
 * @brief Either of two nodes starts again and has forgotten the session.
 */
static void test_start_again(void)
{
    air_begin(2U);
    air_nodes[0].app = air_receive;

    for (uint32_t i = 0U; i < 6U; i++)
    {
        air_on(0U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "x", 1U));
        air_on(1U);
        air_run(5U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(0U), "y", 1U));
        air_run(5U);
        TEST_ASSERT_EQUAL_UINT32(i + 1U, air_nodes[0].got_count);
        TEST_ASSERT_EQUAL_UINT32(i + 1U, air_nodes[1].got_count);
        start_again((uint8_t)(i % 2U));
    }
}

/*****************************************************************************************************/
/**
 * @brief Whoever records messages and sends them again gets nothing in, whenever that is.
 */
static void test_recorded(void)
{
    uint32_t recorded = 0U;

    air_begin(2U);

    for (uint8_t i = 0U; i < 20U; i++)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), &i, 1U));
    }

    recorded = air_count;

    for (uint8_t round = 0U; round < 4U; round++)
    {
        /* The first one was sent without a session, so it comes last: it ends the session. */
        for (uint32_t i = 1U; i <= recorded; i++)
        {
            again(i % recorded);
        }

        TEST_ASSERT_EQUAL_UINT32(20U + round, air_nodes[1].got_count);

        if (round == 1U)
        {
            /* It has forgotten them all. */
            start_again(1U);
        }

        /* And the right one still gets through. */
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "next", 4U));
    }

    TEST_ASSERT_EQUAL_UINT32(24U, air_nodes[1].got_count);
}

/*****************************************************************************************************/
/**
 * @brief Answers that somebody recorded do not pass for the one to another message.
 */
static void test_recorded_answer(void)
{
    uint16_t id = 0U;

    air_begin(2U);
    id = lora.priv.job.id;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "one", 3U));
    TEST_ASSERT_EQUAL_UINT32(FIRST, air_count);

    /* The other node is gone. This one starts again, and happens to begin with the same number. */
    air_nodes[1].app = NULL;
    deaf_node = 1U;
    air_gets = but_deaf;
    start_again(0U);
    lora.priv.job.id = id;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(1U), "two", 3U));

    while (lora_process() == LORA_ERR_BUSY)
    {
        if (air_nodes[0].chip.mode == CHIP_RECEIVE)
        {
            again(1U);
            again(3U);
        }

        /* Without a pause it would never get to send. */
        for (uint32_t i = 0U; i < 200U; i++)
        {
            (void)lora_process();
            air_run(1U);
        }
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_process());
}

/*****************************************************************************************************/
/**
 * @brief An answer that somebody made up without the key counts for nothing.
 */
static void test_forged_answer(void)
{
    uint8_t frame[LORA_HEADER_SIZE + 4U + LORA_TAG_SIZE] = { LORA_NETWORK, 0U, NODE(0U), NODE(1U) };
    uint32_t first = 0U;

    air_begin(2U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "one", 3U));
    air_nodes[1].app = NULL;
    first = air_count;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(1U), "two", 3U));

    while (lora_process() == LORA_ERR_BUSY)
    {
        if ((air_nodes[0].chip.mode == CHIP_RECEIVE) && (lora.priv.job.state == LORA_JOB_ANSWER))
        {
            memcpy(&frame[LORA_AT_ID], &air_packets[first].data[LORA_AT_ID], 2U);
            frame[LORA_AT_FLAGS] = 0x04U | ACK;
            attack(frame, LORA_HEADER_SIZE + LORA_TAG_SIZE);
            frame[LORA_AT_FLAGS] = 0x04U | HELLO;
            attack(frame, sizeof(frame));
        }

        for (uint32_t i = 0U; i < 200U; i++)
        {
            (void)lora_process();
            air_run(1U);
        }
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_process());
    TEST_ASSERT_EQUAL_UINT32(LORA_TRIES, count_of(DATA, first));
}

/*****************************************************************************************************/
/**
 * @brief The new session tells how far it is, so the message in it does not look for a relay.
 */
static void test_near(void)
{
    air_begin(2U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "one", 3U));
    TEST_ASSERT_EQUAL_UINT32(FIRST, air_count);
    TEST_ASSERT_EQUAL_HEX8(LORA_HOPS, air_packets[0].data[LORA_AT_HOPS]);
    TEST_ASSERT_EQUAL_HEX8(0U, air_packets[2].data[LORA_AT_HOPS]);
}

/*****************************************************************************************************/
/**
 * @brief The packet that asked for the session comes once more, before the message in that session.
 */
static void test_between(void)
{
    air_begin(2U);

    /* Node 0 does not hear who does that. */
    air_link(0U, 3U, 0);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(1U), "one", 3U));

    while (count_of(HELLO, 0U) == 0U)
    {
        (void)lora_process();
        osal_pause();
    }

    air_run(lora_packet_ms(LORA_HEADER_SIZE + 4U + LORA_TAG_SIZE) + 1U);
    air_nodes[3].chip.radio = air_nodes[0].chip.radio;
    (void)air_send(3U, air_packets[0].data, air_packets[0].len);
    air_run(lora_packet_ms(air_packets[0].len) + 10U);
    TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[1].got_count);

    while (lora_process() == LORA_ERR_BUSY)
    {
        osal_pause();
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);
    TEST_ASSERT_EQUAL_UINT32(1U, count_of(HELLO, 0U));
}

/*****************************************************************************************************/
/**
 * @brief A node that wants a new session for ever gets three of them for a message, and no more.
 */
static void test_forgetful(void)
{
    air_begin(2U);
    air_nodes[1].app = forget;
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send(NODE(1U), "x", 1U));
    TEST_ASSERT_EQUAL_UINT32(LORA_TRIES + 3U, count_of(DATA, 0U));
    TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[1].got_count);

    /* It is not one of its tries, so with a node that remembers there are all of them again. */
    air_nodes[1].app = air_receive;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "y", 1U));
}

/*****************************************************************************************************/
/**
 * @brief The answer gets lost and the session with it. The message still arrives once only.
 */
static void test_once(void)
{
    uint32_t sent = 0U;

    air_begin(2U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "one", 3U));
    deaf_node = 0U;
    air_gets  = but_deaf;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(1U), "two", 3U));

    while (air_nodes[1].got_count < 2U)
    {
        (void)lora_process();
        osal_pause();
    }

    /* Other nodes took its place in the list. */
    memset(air_nodes[1].lora.priv.peers, 0, sizeof(air_nodes[1].lora.priv.peers));
    air_run(lora_packet_ms(LORA_HEADER_SIZE + LORA_TAG_SIZE) + (4U * LORA_LOOP_MS) + 50U);
    air_gets = NULL;

    while (lora_process() == LORA_ERR_BUSY)
    {
        osal_pause();
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
    TEST_ASSERT_EQUAL_UINT32(2U, air_nodes[1].got_count);

    /* And not once more when somebody recorded it, and it is no longer among the last ones. */
    sent = air_count;
    memset(air_nodes[1].lora.priv.seen, 0, sizeof(air_nodes[1].lora.priv.seen));

    for (uint32_t i = 0U; i < sent; i++)
    {
        again(i);
    }

    TEST_ASSERT_EQUAL_UINT32(2U, air_nodes[1].got_count);
}

/*****************************************************************************************************/
/**
 * @brief The node that asks for a new session keeps quiet until the message comes again.
 */
static void test_hello_first(void)
{
    air_begin(3U);
    air_nodes[1].app = NULL;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(1U), "one", 3U));
    air_nodes[0].app = air_receive;
    air_on(1U);

    /* It has something to say itself, just when the message is there. */
    while (lora.priv.outbox[LORA_OUTBOX - 1U].len == 0U)
    {
        (void)lora_process();
        osal_pause();
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(2U), "me", 2U));

    while (lora_process() == LORA_ERR_BUSY)
    {
        osal_pause();
    }

    TEST_ASSERT_EQUAL_UINT8(DATA, type_of(0U));
    TEST_ASSERT_EQUAL_UINT8(HELLO, type_of(1U));
    TEST_ASSERT_EQUAL_UINT8(0U, air_packets[2].from);
    TEST_ASSERT_EQUAL_UINT8(DATA, type_of(2U));
    TEST_ASSERT_EQUAL_UINT8(ACK, type_of(3U));
}

/*****************************************************************************************************/
/**
 * @brief One bit of a message is changed on its way: it does not come out.
 */
static void test_changed(void)
{
    uint8_t good[256];
    uint8_t bad[256];
    uint8_t len = 0U;
    uint32_t index = 0U;

    for (uint8_t to_all = 0U; to_all < 2U; to_all++)
    {
        air_start();
        air_begin(2U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "one", 3U));
        air_nodes[1].got_count = 0U;

        /* This one does not get there. Somebody has it. */
        deaf_node = 1U;
        air_gets = but_deaf;
        index = air_count;
        TEST_ASSERT_EQUAL((to_all != 0U) ? LORA_ERR_NONE : LORA_ERR_NO_ANSWER,
                          lora_send((to_all != 0U) ? LORA_ALL : NODE(1U), "two", 3U));
        len = air_packets[index].len;
        memcpy(good, air_packets[index].data, len);
        air_gets = NULL;
        air_nodes[3].chip.radio = air_nodes[0].chip.radio;

        for (uint32_t bit = 0U; bit < (8U * len); bit++)
        {
            /* How often it was sent and by how many relays may change on the way. */
            if (((bit / 8U) != LORA_AT_HOPS) && ((bit < 11U) || (bit > 15U)))
            {
                memcpy(bad, good, len);
                bad[bit / 8U] ^= (uint8_t)(1U << (bit % 8U));
                (void)air_send(3U, bad, len);
                air_run(lora_packet_ms(len) + 10U);
            }
        }

        /* Shorter, and longer. */
        (void)air_send(3U, good, (uint8_t)(len - 1U));
        air_run(lora_packet_ms(len) + 10U);
        good[len] = 0U;
        (void)air_send(3U, good, (uint8_t)(len + 1U));
        air_run(LONG_MS / 10U);
        TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[1].got_count);

        /* As it was, it does. */
        if (to_all != 0U)
        {
            (void)air_send(3U, good, len);
            air_run(lora_packet_ms(len) + 10U);
            TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);
            TEST_ASSERT_EQUAL_STRING("two", (const char *)air_nodes[1].got[0].data);
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief After 32768 messages the numbers would begin again, so there is a new session.
 */
static void test_session_ends(void)
{
    uint32_t first = 0U;

    air_begin(2U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "one", 3U));
    lora.priv.job.id += 0x7FF0U;
    first = air_count;

    for (uint32_t i = 0U; i < 30U; i++)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "many", 4U));
        TEST_ASSERT_EQUAL_UINT32(i + 2U, air_nodes[1].got_count);
    }

    TEST_ASSERT_EQUAL_UINT32(1U, count_of(HELLO, first));
}

#if (LORA_HOPS != 0U)
/*****************************************************************************************************/
/**
 * @brief A relay needs no key: it hands on what it cannot read.
 */
static void test_relay_without_key(void)
{
    air_begin(3U);
    air_link(0U, 2U, 0);
    air_on(1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_init(&air_nodes[1].spi, NODE(1U)));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_relay(true));
    air_on(0U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "far", 3U));
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[2].got_count);
    TEST_ASSERT_EQUAL_STRING("far", (const char *)air_nodes[2].got[0].data);
    TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[1].got_count);

    /* The message, the new session, the message in it and the answer, each of them twice. */
    TEST_ASSERT_EQUAL_UINT32(8U, air_count);
    TEST_ASSERT_EQUAL_HEX8(0x01U, air_packets[4].data[LORA_AT_HOPS]);
}
#endif

/*****************************************************************************************************/
/**
 * @brief Sessions are not the same number twice, and never 0, which is none.
 */
static void test_sessions(void)
{
    uint32_t seen[200];

    air_begin(1U);

    for (uint32_t i = 0U; i < 200U; i++)
    {
        seen[i] = lora_session();
        TEST_ASSERT_NOT_EQUAL(0U, seen[i]);

        for (uint32_t j = 0U; j < i; j++)
        {
            TEST_ASSERT_NOT_EQUAL(seen[j], seen[i]);
        }
    }
}

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief The key.
 */
void test_key(void)
{
    RUN_TEST(test_aes);
    RUN_TEST(test_aes_table);
    RUN_TEST(test_sealed);
    RUN_TEST(test_no_key);
    RUN_TEST(test_hidden);
    RUN_TEST(test_wrong_key);
    RUN_TEST(test_start_again);
    RUN_TEST(test_recorded);
    RUN_TEST(test_recorded_answer);
    RUN_TEST(test_forged_answer);
    RUN_TEST(test_near);
    RUN_TEST(test_between);
    RUN_TEST(test_forgetful);
    RUN_TEST(test_once);
    RUN_TEST(test_hello_first);
    RUN_TEST(test_changed);
    RUN_TEST(test_session_ends);
#if (LORA_HOPS != 0U)
    RUN_TEST(test_relay_without_key);
#endif
    RUN_TEST(test_sessions);
}

#else

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Nothing: this build has no key.
 */
void test_key(void)
{
}

#endif /* LORA_USE_KEY */
