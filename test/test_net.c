/**
 * @file        test_net.c
 * @brief       The network: answers, tries, relays.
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

#if (LORA_USE_NETWORK != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* What a packet is, in its second byte. */
#define DATA                    0x00U
#define ACK                     0x01U
#define HELLO                   0x02U

/* The packets that the first message to a node takes. With a key it is asked for a session first. */
#define FIRST                   ((LORA_USE_KEY != 0) ? 4U : 2U)

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

/* The next packets of this kind that this node does not get. */
static uint8_t  lose_type;
static uint8_t  lose_node;
static uint32_t lose_count;

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static uint8_t  type_of(uint32_t index);
static uint32_t count_of(uint8_t type, uint32_t first);
static void     no_overlaps(uint32_t first);
static bool     lose(const air_packet_t *packet, uint8_t node);
static void     lose_next(uint8_t type, uint8_t node, uint32_t count);
static void     only_process(void);
static void     set_relay(uint8_t place, bool on);
static void     meet(uint8_t a, uint8_t b);
static void     send_as(uint8_t place, uint8_t number, uint8_t to, uint16_t id, const char *text);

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
    return air_packets[index].data[LORA_AT_FLAGS] & 0x03U;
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
 * @brief No two packets were on the air at once.
 *
 * @param[in] first  The first one to look at.
 */
static void no_overlaps(uint32_t first)
{
    for (uint32_t i = first + 1U; i < air_count; i++)
    {
        TEST_ASSERT_GREATER_OR_EQUAL_UINT64(air_packets[i - 1U].end, air_packets[i].start);
    }
}

/*****************************************************************************************************/
/**
 * @brief Lose what lose_next() said.
 *
 * @param[in] packet  A packet.
 * @param[in] node    Who would get it.
 * @return false if it does not.
 */
static bool lose(const air_packet_t *packet, uint8_t node)
{
    bool lost = (node == lose_node) && ((packet->data[LORA_AT_FLAGS] & 0x03U) == lose_type) &&
                (lose_count != 0U);

    lose_count -= lost ? 1U : 0U;

    return !lost;
}

/*****************************************************************************************************/
/**
 * @brief The next packets of a kind do not get to a node.
 *
 * @param[in] type   The kind.
 * @param[in] node   The node.
 * @param[in] count  How many.
 */
static void lose_next(uint8_t type, uint8_t node, uint32_t count)
{
    lose_type  = type;
    lose_node  = node;
    lose_count = count;
    air_gets   = lose;
}

/*****************************************************************************************************/
/**
 * @brief An app that never looks whether a message came.
 */
static void only_process(void)
{
    (void)lora_process();
}

/*****************************************************************************************************/
/**
 * @brief Make a node a relay, or not.
 *
 * @param[in] place  The node.
 * @param[in] on     true: yes.
 */
static void set_relay(uint8_t place, bool on)
{
    uint8_t before = air_node;

    air_on(place);
    TEST_ASSERT_EQUAL((on && (LORA_HOPS == 0U)) ? LORA_ERR_UNSUPPORTED : LORA_ERR_NONE,
                      lora_set_relay(on));
    air_on(before);
}

/*****************************************************************************************************/
/**
 * @brief Two nodes talk once in both directions, so they know each other.
 *
 * @param[in] a  One of them.
 * @param[in] b  The other one.
 */
static void meet(uint8_t a, uint8_t b)
{
    uint8_t before = air_node;
    void (*apps[2])(void) = { air_nodes[a].app, air_nodes[b].app };

    air_nodes[a].app = air_receive;
    air_nodes[b].app = air_receive;
    air_on(a);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(b), "meet", 4U));
    air_on(b);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(a), "meet", 4U));
    air_on(before);
    air_run(500U);
    air_nodes[a].app = apps[0];
    air_nodes[b].app = apps[1];
    air_nodes[a].got_count = 0U;
    air_nodes[b].got_count = 0U;
}

/*****************************************************************************************************/
/**
 * @brief Send a message as if there were a node with that number. Without a key only.
 *
 * @param[in] place   The node whose antenna it has.
 * @param[in] number  The number it says it has.
 * @param[in] to      Whom it is for.
 * @param[in] id      The number of the message.
 * @param[in] text    The message.
 */
static void send_as(uint8_t place, uint8_t number, uint8_t to, uint16_t id, const char *text)
{
    uint8_t frame[LORA_HEADER_SIZE + 20U] = { LORA_NETWORK, DATA, to, number, (uint8_t)id,
                                              (uint8_t)(id >> 8), 0U };

    memcpy(&frame[LORA_AT_DATA], text, strlen(text));
    (void)air_send(place, frame, (uint8_t)(LORA_HEADER_SIZE + strlen(text)));
    air_run(lora_packet_ms(LORA_HEADER_SIZE + 20U) + 10U);
}

/*****************************************************************************************************/
/**
 * @brief A message goes out, is taken, and is answered.
 */
static void test_send(void)
{
    const lora_message_t *message = &air_nodes[1].got[0];
    const uint8_t *data = NULL;
    const uint8_t *ack = NULL;
    uint32_t secure = (LORA_USE_KEY != 0) ? 0x04U : 0U;

    air_begin(3U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "hello", 5U));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);
    TEST_ASSERT_EQUAL_UINT8(NODE(0U), message->from);
    TEST_ASSERT_EQUAL_UINT8(NODE(1U), message->to);
    TEST_ASSERT_EQUAL_UINT8(0U, message->hops);
    TEST_ASSERT_EQUAL_UINT8(5U, message->len);
    TEST_ASSERT_EQUAL_STRING("hello", (const char *)message->data);
    TEST_ASSERT_INT16_WITHIN(1, AIR_RSSI, lora.data.rssi);
    TEST_ASSERT_EQUAL_INT8(9, lora.data.snr);

    /* Nobody else thought it was for them. */
    TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[2].got_count);
    TEST_ASSERT_EQUAL_INT16(0, air_nodes[2].lora.data.rssi);

    /* The packets, byte by byte. */
    TEST_ASSERT_EQUAL_UINT32(FIRST, air_count);
    data = air_packets[FIRST - 2U].data;
    ack  = air_packets[FIRST - 1U].data;
    TEST_ASSERT_EQUAL_UINT8(LORA_HEADER_SIZE + 5U + LORA_TAG_SIZE, air_packets[FIRST - 2U].len);
    TEST_ASSERT_EQUAL_HEX8(LORA_NETWORK, data[0]);
    TEST_ASSERT_EQUAL_HEX8(secure | ((FIRST - 2U) << 3), data[1]);
    TEST_ASSERT_EQUAL_HEX8(NODE(1U), data[2]);
    TEST_ASSERT_EQUAL_HEX8(NODE(0U), data[3]);
    TEST_ASSERT_EQUAL_HEX16(lora.priv.job.id, data[4] | ((uint32_t)data[5] << 8));
    TEST_ASSERT_EQUAL_UINT8(LORA_HEADER_SIZE + LORA_TAG_SIZE, air_packets[FIRST - 1U].len);
    TEST_ASSERT_EQUAL_HEX8(LORA_NETWORK, ack[0]);
    TEST_ASSERT_EQUAL_HEX8(data[1] | ACK, ack[1]);
    TEST_ASSERT_EQUAL_HEX8(NODE(0U), ack[2]);
    TEST_ASSERT_EQUAL_HEX8(NODE(1U), ack[3]);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(&data[4], &ack[4], 2U);
#if (LORA_USE_KEY == 0)
    TEST_ASSERT_EQUAL_HEX8(LORA_HOPS, data[6]);
    TEST_ASSERT_EQUAL_HEX8(0U, ack[6]);
    TEST_ASSERT_EQUAL_MEMORY("hello", &data[7], 5U);
#endif

    /* And with nothing in it: is that node there? */
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), NULL, 0U));
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[2].got_count);
    TEST_ASSERT_EQUAL_UINT8(0U, air_nodes[2].got[0].len);
    TEST_ASSERT_EQUAL_HEX8(0U, air_nodes[2].got[0].data[0]);
    TEST_ASSERT_EQUAL_HEX8(0U, air_packets[FIRST].data[LORA_AT_FLAGS] >> 4);

    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_send(NODE(0U), "me", 2U));
}

/*****************************************************************************************************/
/**
 * @brief A number that all nodes share cannot be the one of a node.
 */
static void test_number(void)
{
    air_on(0U);
    TEST_ASSERT_EQUAL(LORA_ERR_INVALID, lora_init(&air_nodes[0].spi, LORA_ALL));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_init(&air_nodes[0].spi, 0U));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_init(&air_nodes[0].spi, 254U));
}

/*****************************************************************************************************/
/**
 * @brief A node that is not there: all tries, and then it says so.
 */
static void test_missing(void)
{
    uint32_t start = 0U;
    uint32_t most = 0U;

    air_begin(1U);
    start = HAL_GetTick();
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send(NODE(3U), "x", 1U));
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_process());
    TEST_ASSERT_EQUAL_UINT32(LORA_TRIES, air_count);

    for (uint8_t i = 0U; i < LORA_TRIES; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(i, air_packets[i].data[LORA_AT_FLAGS] >> 4);
        TEST_ASSERT_EQUAL_HEX8(LORA_HOPS, air_packets[i].data[LORA_AT_HOPS]);
        TEST_ASSERT_EQUAL_HEX8_ARRAY(&air_packets[0].data[LORA_AT_ID],
                                     &air_packets[i].data[LORA_AT_ID], 2U);
    }

    /* The time of the README's formula. */
    most = LORA_TRIES * (lora_net_answer_ms() + lora_air_time_ms(1U) + (2U * lora_window_ms()));
    TEST_ASSERT_LESS_THAN_UINT32(most, HAL_GetTick() - start);
    TEST_ASSERT_GREATER_THAN_UINT32((LORA_TRIES - 1U) * lora_net_answer_ms(), HAL_GetTick() - start);
}

/*****************************************************************************************************/
/**
 * @brief Messages and answers that get lost are sent again, and come out once.
 */
static void test_lost(void)
{
    uint32_t first = 0U;

    air_begin(2U);
    meet(0U, 1U);

    for (uint32_t lost = 0U; lost < LORA_TRIES; lost++)
    {
        first = air_count;
        lose_next(DATA, 1U, lost);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "data", 4U));
        TEST_ASSERT_EQUAL_UINT32(lost + 1U, count_of(DATA, first));
        TEST_ASSERT_EQUAL_UINT32(1U, count_of(ACK, first));

        first = air_count;
        lose_next(ACK, 0U, lost);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "ack", 3U));
        TEST_ASSERT_EQUAL_UINT32(lost + 1U, count_of(DATA, first));
        TEST_ASSERT_EQUAL_UINT32(lost + 1U, count_of(ACK, first));
        TEST_ASSERT_EQUAL_UINT32((lost + 1U) * 2U, air_nodes[1].got_count);
    }

    /* None gets there. */
    lose_next(DATA, 1U, LORA_TRIES);
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send(NODE(1U), "data", 4U));
    TEST_ASSERT_EQUAL_UINT32(LORA_TRIES * 2U, air_nodes[1].got_count);

    /* It has it, but this node cannot know. */
    lose_next(ACK, 0U, LORA_TRIES);
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send(NODE(1U), "ack", 3U));
    TEST_ASSERT_EQUAL_UINT32((LORA_TRIES * 2U) + 1U, air_nodes[1].got_count);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "next", 4U));
    TEST_ASSERT_EQUAL_UINT32((LORA_TRIES * 2U) + 2U, air_nodes[1].got_count);
}

/*****************************************************************************************************/
/**
 * @brief The time for an answer is what all steps on the way can take together.
 */
static void test_times(void)
{
    uint32_t window = 0U;
    uint32_t place = 0U;
    uint32_t ack = 0U;
    uint32_t data = 0U;
    uint32_t quiet = 0U;
    uint32_t places = 0U;
    uint32_t hop = 0U;

    air_begin(1U);
    window = lora_window_ms();
    place  = window / 8U;
    data   = lora_packet_ms(LORA_HEADER_SIZE + 20U + LORA_TAG_SIZE);
    ack    = lora_packet_ms(LORA_HEADER_SIZE + LORA_TAG_SIZE + ((LORA_USE_KEY != 0) ? 4U : 0U));
    quiet  = place + ack;
    quiet += 4U * LORA_LOOP_MS;
    TEST_ASSERT_EQUAL_UINT32(quiet, lora_net_quiet_ms());

    for (uint8_t attempt = 1U; attempt <= 4U; attempt++)
    {
        for (uint8_t hops = 0U; hops <= LORA_HOPS; hops++)
        {
            lora.priv.job.len     = 20U;
            lora.priv.job.attempt = attempt;
            lora.priv.job.hops    = hops;

            /* A relay is quiet, chooses, and looks at the air, on the way there and back. */
            places = (attempt == 1U) ? 2U : 4U;
            hop    = quiet + (places * (data + window)) + (places * (ack + window));
            hop   += (2U * place) + (6U * LORA_LOOP_MS);
            TEST_ASSERT_EQUAL_UINT32((hops * hop) + quiet + window + LORA_LOOP_MS + 20U,
                                     lora_net_answer_ms());
        }
    }
}

#if (LORA_USE_KEY == 0)
/*****************************************************************************************************/
/**
 * @brief The last 16 messages are remembered, by all bits of who sent them and of their number.
 */
static void test_remembered(void)
{
    uint32_t count = 0U;

    air_begin(2U);
    air_nodes[2].chip.radio = air_nodes[0].chip.radio;

    for (uint8_t bit = 0U; bit < 24U; bit++)
    {
        send_as(2U, 0x55U, LORA_ALL, 0x1234U, "a");
        count += ((bit % 15U) == 0U) ? 1U : 0U;
        TEST_ASSERT_EQUAL_UINT32(count, air_nodes[1].got_count);
        send_as(2U, 0x55U ^ (uint8_t)((1UL << bit) >> 16), LORA_ALL,
                0x1234U ^ (uint16_t)(1UL << bit), "b");
        count++;
        TEST_ASSERT_EQUAL_UINT32(count, air_nodes[1].got_count);

        if ((bit % 15U) == 14U)
        {
            /* There are 16 of them now. One more, and the first is forgotten. */
            send_as(2U, 0x55U, LORA_ALL, 0x1234U, "a");
            TEST_ASSERT_EQUAL_UINT32(count, air_nodes[1].got_count);
            send_as(2U, 0x55U, LORA_ALL, 0x4321U, "c");
            count++;
        }
    }
}

#endif
/*****************************************************************************************************/
/**
 * @brief Someone waits for an answer, so it goes before the message of this node.
 */
static void test_answer_first(void)
{
    air_begin(2U);
    meet(0U, 1U);
    air_nodes[1].app = air_receive;
    air_on(1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(0U), "ask", 3U));
    air_on(0U);

    while (!lora.priv.incoming)
    {
        (void)lora_process();
        osal_pause();
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(1U), "tell", 4U));

    while (lora_process() == LORA_ERR_BUSY)
    {
        osal_pause();
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
    TEST_ASSERT_EQUAL_UINT8(ACK, type_of(FIRST + FIRST + 1U));
    TEST_ASSERT_EQUAL_UINT8(DATA, type_of(FIRST + FIRST + 2U));
    TEST_ASSERT_EQUAL_UINT32(FIRST + FIRST + 4U, air_count);
}

/*****************************************************************************************************/
/**
 * @brief The answer gives the other node the time to listen, and no more than that.
 */
static void test_answer_time(void)
{
    uint32_t gap = 0U;

    air_begin(3U);
    meet(0U, 1U);

    for (uint32_t i = 1U; i <= 20U; i++)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "x", 1U));
        TEST_ASSERT_EQUAL_UINT8(ACK, type_of(air_count - 1U));
        gap = (uint32_t)(air_packets[air_count - 1U].start - air_packets[air_count - 2U].end) / 1000U;
        TEST_ASSERT_UINT32_WITHIN(((lora_window_ms() / 8U) + 4U) / 2U,
                                  LORA_LOOP_MS + (((lora_window_ms() / 8U) + 4U) / 2U), gap);

        /* With the answer it is over, so the others need not wait for anything. */
        air_run(5U);
        TEST_ASSERT_LESS_THAN_UINT32(lora_window_ms(), air_nodes[2].lora.priv.hold_ms);
    }
}

#if (LORA_USE_KEY == 0) && (LORA_HOPS > 0U)
/*****************************************************************************************************/
/**
 * @brief An answer goes before the packet that this node repeats for others.
 */
static void test_answer_before_relay(void)
{
    /* One relay may repeat this. */
    uint8_t far[LORA_HEADER_SIZE + 3U] = { LORA_NETWORK, DATA, 0x66U, 0x55U, 1U, 0U, 0x01U };

    air_begin(2U);
    set_relay(1U, true);
    air_nodes[2].chip.radio = air_nodes[0].chip.radio;
    lora.priv.relay = false;
    memcpy(&far[LORA_AT_DATA], "far", 3U);
    (void)air_send(2U, far, sizeof(far));
    air_run(lora_packet_ms(sizeof(far)) + 5U);
    send_as(2U, 0x55U, NODE(1U), 2U, "near");
    air_run(LONG_MS / 10U);
    TEST_ASSERT_EQUAL_UINT32(4U, air_count);
    TEST_ASSERT_EQUAL_UINT8(ACK, type_of(2U));
    TEST_ASSERT_EQUAL_UINT8(DATA, type_of(3U));
    TEST_ASSERT_EQUAL_HEX8(0x11U, air_packets[3].data[LORA_AT_HOPS]);
}

#endif
/*****************************************************************************************************/
/**
 * @brief What waits in the outbox: answers first, then the one that has waited the longest.
 */
static void test_order(void)
{
    /* Whether it is an answer, and since when it waits. */
    static const struct { bool urgent; uint8_t since; uint8_t turn; } waits[] =
    {
        { false, 30U, 3U }, { true, 10U, 1U }, { false, 40U, 2U }, { true, 20U, 0U },
    };
    lora_packet_t *packet = NULL;

    air_begin(1U);

    for (uint8_t i = 0U; (i < 4U) && (LORA_OUTBOX >= 4U); i++)
    {
        packet = &lora.priv.outbox[i];
        packet->urgent = waits[i].urgent;
        packet->since  = HAL_GetTick() - waits[i].since;
        packet->len    = LORA_HEADER_SIZE + 1U;
        packet->frame[LORA_AT_DATA] = waits[i].turn;
    }

    air_run(LONG_MS / 10U);

    for (uint32_t i = 0U; i < (LONG_MS / 10U); i++)
    {
        (void)lora_process();
        air_run(1U);
    }

    for (uint8_t i = 0U; (i < 4U) && (LORA_OUTBOX >= 4U); i++)
    {
        TEST_ASSERT_EQUAL_UINT8(i, air_packets[i].data[LORA_AT_DATA]);
    }

    TEST_ASSERT_EQUAL_UINT32((LORA_OUTBOX >= 4U) ? 4U : 0U, air_count);
}

/*****************************************************************************************************/
/**
 * @brief Somebody was on the air, and it is not known what it was: only an answer goes out at once.
 */
static void test_after_taken(void)
{
    uint32_t checks = 0U;

    for (uint8_t urgent = 0U; urgent < 2U; urgent++)
    {
        air_start();
        air_begin(1U);
        air_nodes[0].chip.noisy = true;

        if (urgent != 0U)
        {
            lora.priv.outbox[0].urgent = true;
            lora.priv.outbox[0].len    = LORA_HEADER_SIZE;
        }
        else
        {
            TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(LORA_ALL, "x", 1U));
        }

        while (lora.priv.taken == 0U)
        {
            (void)lora_process();
            osal_pause();
        }

        air_nodes[0].chip.noisy = false;
        checks = air_nodes[0].chip.checks;

        while (air_count == 0U)
        {
            (void)lora_process();
            osal_pause();
        }

        TEST_ASSERT_EQUAL_UINT32((urgent != 0U) ? 1U : 2U, air_nodes[0].chip.checks - checks);
    }
}

/*****************************************************************************************************/
/**
 * @brief To all: everybody gets it, and nobody answers.
 */
static void test_all(void)
{
    air_begin(4U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "all", 3U));
    TEST_ASSERT_UINT64_WITHIN(5000U, air_packets[0].end, air_now);
    air_run(20000U);
    TEST_ASSERT_EQUAL_UINT32(1U, air_count);

    for (uint8_t i = 1U; i < 4U; i++)
    {
        TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[i].got_count);
        TEST_ASSERT_EQUAL_UINT8(LORA_ALL, air_nodes[i].got[0].to);
        TEST_ASSERT_EQUAL_UINT8(NODE(0U), air_nodes[i].got[0].from);
        TEST_ASSERT_EQUAL_STRING("all", (const char *)air_nodes[i].got[0].data);
    }
}

/*****************************************************************************************************/
/**
 * @brief Packets of others, and those that make no sense, do nothing.
 */
static void test_strange(void)
{
    uint8_t frame[255] = { 0U };
    uint32_t others = 0U;

    air_begin(2U);
    air_run(100U);
    air_nodes[2].chip.radio = air_nodes[1].chip.radio;
    frame[LORA_AT_NETWORK] = LORA_NETWORK;
    frame[LORA_AT_FLAGS]   = (LORA_USE_KEY != 0) ? 0x04U : 0U;
    frame[LORA_AT_TO]      = NODE(1U);
    frame[LORA_AT_FROM]    = 77U;

    /* Too short for a header, or for a tag. */
    for (uint8_t len = 0U; len < (LORA_HEADER_SIZE + LORA_TAG_SIZE); len++)
    {
        (void)air_send(2U, frame, len);
        others++;
        air_run(lora_packet_ms(len) + 5U);
    }

    /* Longer than any of this network. */
    (void)air_send(2U, frame, (LORA_FRAME_MAX < 255U) ? 255U : 3U);
    others++;
    air_run(lora_packet_ms(255U) + 5U);

    /* Of another network, of a kind there is not, and with this node's own number. */
    frame[LORA_AT_NETWORK] = LORA_NETWORK + 1U;
    (void)air_send(2U, frame, 30U);
    others++;
    air_run(lora_packet_ms(30U) + 5U);
    frame[LORA_AT_NETWORK] = LORA_NETWORK;
    frame[LORA_AT_FLAGS]  |= 0x03U;
    (void)air_send(2U, frame, 30U);
    others++;
    air_run(lora_packet_ms(30U) + 5U);
    frame[LORA_AT_FLAGS] &= 0xFCU;
    frame[LORA_AT_FROM]   = NODE(1U);
    (void)air_send(2U, frame, 30U);
    others++;
    air_run(lora_packet_ms(30U) + 5U);

    /* With a key in a network that has none, and the other way round. */
    frame[LORA_AT_FROM]   = 78U;
    frame[LORA_AT_FLAGS] ^= 0x04U;
    (void)air_send(2U, frame, 30U);
    others++;
    air_run(lora_packet_ms(30U) + 5U);

    air_run(10000U);
    TEST_ASSERT_EQUAL_UINT32(others, air_count);
    TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[1].got_count);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "all is well", 11U));
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);
}

/*****************************************************************************************************/
/**
 * @brief A full inbox: no answer, until there is room again. Nothing is lost or comes twice.
 */
static void test_inbox_full(void)
{
    uint8_t number = 0U;

    air_begin(2U);
    air_nodes[1].app = only_process;

    for (number = 0U; number < LORA_INBOX; number++)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), &number, 1U));
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send(NODE(1U), "full", 4U));
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(1U), &number, 1U));
    air_run(lora_air_time_ms(1U) * 2U);
    TEST_ASSERT_EQUAL(LORA_ERR_BUSY, lora_process());

    /* Now it takes them, while the last one is still being tried. */
    air_nodes[1].app = air_receive;
    while (lora_process() == LORA_ERR_BUSY)
    {
        osal_pause();
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
    air_run(10U);
    TEST_ASSERT_EQUAL_UINT32(LORA_INBOX + 1U, air_nodes[1].got_count);

    for (uint8_t i = 0U; i <= LORA_INBOX; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(i, air_nodes[1].got[i].data[0]);
    }
}

/*****************************************************************************************************/
/**
 * @brief Two nodes that send to each other at the same moment.
 */
static void test_both_ways(void)
{
    air_begin(2U);
    air_nodes[0].app = air_receive;

    for (uint32_t i = 1U; i <= 20U; i++)
    {
        air_on(0U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(1U), "to 1", 4U));
        air_on(1U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(0U), "to 0", 4U));
        air_on(AIR_NOBODY);
        air_run(LONG_MS);
        air_on(0U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
        air_on(1U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
        TEST_ASSERT_EQUAL_UINT32(i, air_nodes[0].got_count);
        TEST_ASSERT_EQUAL_UINT32(i, air_nodes[1].got_count);
    }
}

/*****************************************************************************************************/
/**
 * @brief Four nodes that send to the same one at the same moment.
 */
static void test_crowd(void)
{
    uint32_t good = 0U;

    air_begin(5U);
    air_nodes[0].app = air_receive;

    for (uint32_t i = 0U; i < 8U; i++)
    {
        for (uint8_t node = 1U; node < 5U; node++)
        {
            air_on(node);
            TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(0U), &node, 1U));
        }

        air_on(AIR_NOBODY);
        air_run(LONG_MS);

        for (uint8_t node = 1U; node < 5U; node++)
        {
            air_on(node);
            good += (lora_process() == LORA_ERR_NONE) ? 1U : 0U;
        }

        air_on(AIR_NOBODY);
    }

    /* They all begin at once, the worst that can be. Four tries are enough nearly always. */
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(30U, good);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(good, air_nodes[0].got_count);
}

/*****************************************************************************************************/
/**
 * @brief A message comes in while this node waits for an answer.
 */
static void test_while_sending(void)
{
    lora_message_t message;

    air_begin(2U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(4U), "nobody", 6U));
    air_run(lora_air_time_ms(6U) + 100U);
    air_on(1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(0U), "hello", 5U));
    air_on(0U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_receive(&message, LONG_MS));
    TEST_ASSERT_EQUAL_STRING("hello", (const char *)message.data);
    air_run(5U);
    TEST_ASSERT_EQUAL(LORA_ERR_BUSY, lora_process());

    while (lora_process() == LORA_ERR_BUSY)
    {
        osal_pause();
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_process());
    air_on(1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
}

/*****************************************************************************************************/
/**
 * @brief One message at a time: lora_send_nb() refuses the next one, lora_send() waits.
 */
static void test_one_at_a_time(void)
{
    air_begin(3U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(1U), "one", 3U));
    TEST_ASSERT_EQUAL(LORA_ERR_BUSY, lora_process());
    TEST_ASSERT_EQUAL(LORA_ERR_BUSY, lora_send_nb(NODE(2U), "two", 3U));
    TEST_ASSERT_EQUAL(LORA_ERR_BUSY, lora_set_power(LORA_POWER));
    TEST_ASSERT_EQUAL(LORA_ERR_BUSY, lora_set_frequency(LORA_FREQUENCY));
    TEST_ASSERT_EQUAL(LORA_ERR_BUSY, lora_set_range(LORA_RANGE_FAST));
    TEST_ASSERT_EQUAL(LORA_ERR_BUSY, lora_set_sync_word(0x34U));
    TEST_ASSERT_EQUAL(LORA_ERR_BUSY, lora_sleep());
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "three", 5U));
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[2].got_count);
    TEST_ASSERT_EQUAL_STRING("one", (const char *)air_nodes[1].got[0].data);
    TEST_ASSERT_EQUAL_STRING("three", (const char *)air_nodes[2].got[0].data);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_power(LORA_POWER));
}

/*****************************************************************************************************/
/**
 * @brief While its answer still has to go, a node does not sleep.
 */
static void test_sleep_after_answer(void)
{
    air_begin(2U);
    meet(0U, 1U);
    air_nodes[0].app = air_receive;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(1U), "one", 3U));

    while (air_nodes[1].got_count == 0U)
    {
        (void)lora_process();
        osal_pause();
    }

    air_on(1U);
    TEST_ASSERT_EQUAL(LORA_ERR_BUSY, lora_sleep());
    TEST_ASSERT_EQUAL(LORA_ERR_BUSY, lora_set_power(LORA_POWER));

    while (lora_sleep() == LORA_ERR_BUSY)
    {
        (void)lora_process();
        osal_pause();
    }

    air_on(0U);
    air_nodes[1].app = NULL;
    air_run(5U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
}

/*****************************************************************************************************/
/**
 * @brief A node that comes back to the library every LORA_LOOP_MS only is quick enough.
 */
static void test_slow_node(void)
{
    uint32_t first = 0U;

    air_begin(2U);
    meet(0U, 1U);
    air_nodes[1].every_ms = LORA_LOOP_MS;
    air_nodes[0].app      = air_receive;
    air_nodes[0].every_ms = LORA_LOOP_MS;

    for (uint32_t i = 0U; i < 25U; i++)
    {
        first = air_count;
        air_run(i * 7U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "slow", 4U));
        TEST_ASSERT_EQUAL_UINT32(first + 2U, air_count);
    }

    /* Both of them. */
    air_nodes[1].got_count = 0U;

    for (uint32_t i = 0U; i < 25U; i++)
    {
        first = air_count;
        air_on(0U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(1U), "slow", 4U));
        air_on(AIR_NOBODY);
        air_run((LONG_MS / 20U) + (i * 7U));
        TEST_ASSERT_EQUAL_UINT32(first + 2U, air_count);
        TEST_ASSERT_EQUAL_UINT32(i + 1U, air_nodes[1].got_count);
        air_on(0U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
    }
}

/*****************************************************************************************************/
/**
 * @brief Whoever hears a message for another node is quiet until that one has answered.
 */
static void test_quiet(void)
{
    uint32_t first = 0U;

    /* With a key and room for one session only, there is a new one for each message. */
    if ((LORA_PEERS < 2U) && (LORA_TAG_SIZE != 0U))
    {
        return;
    }

    air_begin(3U);
    meet(0U, 1U);
    meet(2U, 0U);
    air_nodes[0].app = air_receive;
    air_nodes[1].every_ms = LORA_LOOP_MS;

    for (uint32_t i = 0U; i < 20U; i++)
    {
        first = air_count;
        air_on(0U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(1U), "to 1", 4U));
        air_on(AIR_NOBODY);
        air_run((lora_air_time_ms(4U) * (i + 1U)) / 20U);
        air_run(5U);
        air_on(2U);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(0U), "to 0", 4U));
        air_on(AIR_NOBODY);
        air_run(LONG_MS / 10U);
        TEST_ASSERT_EQUAL_UINT32(first + 4U, air_count);
        TEST_ASSERT_EQUAL_UINT8(ACK, type_of(first + 1U));
        no_overlaps(first);
    }
}

/*****************************************************************************************************/
/**
 * @brief The numbers of the messages begin again after 65536 of them.
 */
static void test_numbers_wrap(void)
{
    air_begin(2U);
    meet(0U, 1U);
    lora.priv.job.id = 0xFFFCU;

    for (uint8_t i = 0U; i < 8U; i++)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), &i, 1U));
        TEST_ASSERT_EQUAL_UINT32(i + 1U, air_nodes[1].got_count);
        TEST_ASSERT_EQUAL_UINT8(i, air_nodes[1].got[i].data[0]);
    }

    TEST_ASSERT_EQUAL_UINT16(4U, lora.priv.job.id);
}

/*****************************************************************************************************/
/**
 * @brief More nodes than LORA_PEERS talk to this one, and it to them.
 */
static void test_many_nodes(void)
{
    lora_message_t message;

    air_begin(2U);
    air_nodes[1].app = NULL;
    air_nodes[2].chip.radio = air_nodes[1].chip.radio;

    for (uint8_t i = 0U; i < 40U; i++)
    {
        send_as(2U, (uint8_t)(100U + i), NODE(0U), 7U, "one of many");
#if (LORA_USE_KEY == 0)
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_receive(&message, 0U));
        TEST_ASSERT_EQUAL_UINT8(100U + i, message.from);
        TEST_ASSERT_EQUAL_STRING("one of many", (const char *)message.data);
        (void)lora_receive(&message, lora_net_answer_ms());
        TEST_ASSERT_EQUAL_UINT32((2U * i) + 2U, air_count);
        TEST_ASSERT_EQUAL_UINT8(ACK, type_of(air_count - 1U));
        TEST_ASSERT_EQUAL_UINT8(100U + i, air_packets[air_count - 1U].data[LORA_AT_TO]);
#else
        /* It has no key, and a message without one gets nothing. */
        TEST_ASSERT_EQUAL(LORA_ERR_TIMEOUT, lora_receive(&message, 1000U));
        TEST_ASSERT_EQUAL_UINT32(i + 1U, air_count);
#endif
    }

    air_nodes[1].app = air_receive;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "still there", 11U));

    for (uint8_t i = 0U; i < 12U; i++)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send((uint8_t)(100U + i), "x", 1U));
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "still there", 11U));
    TEST_ASSERT_EQUAL_UINT32(2U, air_nodes[1].got_count);
}

/*****************************************************************************************************/
/**
 * @brief Every node talks to every other one, many times.
 */
static void test_all_with_all(void)
{
    air_begin(4U);

    for (uint8_t i = 0U; i < 4U; i++)
    {
        air_nodes[i].app = air_receive;
    }

    for (uint32_t i = 0U; i < 36U; i++)
    {
        uint8_t from = (uint8_t)(i % 4U);
        uint8_t to = (uint8_t)((from + 1U + ((i / 4U) % 3U)) % 4U);
        uint32_t before = air_nodes[to].got_count;

        air_on(from);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(to), &from, 1U));
        air_run(2U);
        TEST_ASSERT_EQUAL_UINT32(before + 1U, air_nodes[to].got_count);
        TEST_ASSERT_EQUAL_UINT8(from, air_nodes[to].got[before].data[0]);
        TEST_ASSERT_EQUAL_UINT8(NODE(from), air_nodes[to].got[before].from);
    }
}

/*****************************************************************************************************/
/**
 * @brief A relay carries messages and answers to where the two do not hear each other.
 */
static void test_relay(void)
{
    uint32_t first = 0U;

    air_begin(3U);
    air_link(0U, 2U, 0);
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send(NODE(2U), "far", 3U));
    set_relay(1U, true);

#if (LORA_HOPS == 0U)
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send(NODE(2U), "far", 3U));
    (void)first;
#else
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "far", 3U));
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[2].got_count);
    TEST_ASSERT_EQUAL_UINT8(1U, air_nodes[2].got[0].hops);
    TEST_ASSERT_EQUAL_UINT8(NODE(0U), air_nodes[2].got[0].from);
    TEST_ASSERT_EQUAL_STRING("far", (const char *)air_nodes[2].got[0].data);
    TEST_ASSERT_EQUAL_UINT32(0U, air_nodes[1].got_count);

    /* From now on it knows how far it is. */
    for (uint32_t i = 0U; i < 10U; i++)
    {
        first = air_count;
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "again", 5U));
        TEST_ASSERT_EQUAL_UINT32(first + 4U, air_count);
        TEST_ASSERT_EQUAL_HEX8(0x01U, air_packets[first].data[LORA_AT_HOPS]);
        TEST_ASSERT_EQUAL_HEX8(0x11U, air_packets[first + 1U].data[LORA_AT_HOPS]);
        TEST_ASSERT_EQUAL_HEX8(0x01U, air_packets[first + 2U].data[LORA_AT_HOPS]);
        TEST_ASSERT_EQUAL_HEX8(0x11U, air_packets[first + 3U].data[LORA_AT_HOPS]);
        no_overlaps(first);
    }

    /* And so does the other one, which never sent anything. */
    first = air_count;
    air_nodes[0].app = air_receive;
    air_on(2U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(0U), "back", 4U));
    TEST_ASSERT_EQUAL_HEX8(0x01U, air_packets[first].data[LORA_AT_HOPS]);
    air_on(0U);

    /* The relay is a node like the others. */
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(1U), "you", 3U));
    TEST_ASSERT_EQUAL_UINT32(1U, air_nodes[1].got_count);

    set_relay(1U, false);
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send(NODE(2U), "far", 3U));
#endif
}

#if (LORA_HOPS != 0U)
/*****************************************************************************************************/
/**
 * @brief How often the last message was sent by its own node.
 *
 * @param[in] first  The first packet to look at.
 * @return How often.
 */
static uint32_t tries_of(uint32_t first)
{
    uint32_t count = 0U;

    for (uint32_t i = first; i < air_count; i++)
    {
        count += ((type_of(i) == DATA) && ((air_packets[i].data[LORA_AT_HOPS] >> 4) == 0U)) ? 1U : 0U;
    }

    return count;
}

/*****************************************************************************************************/
/**
 * @brief As many relays one after another as this network allows, all as slow as allowed.
 */
static void test_chain(void)
{
    uint8_t relays = (LORA_HOPS < 3U) ? LORA_HOPS : 3U;
    uint8_t last = (uint8_t)(relays + 1U);
    uint32_t first = 0U;

    air_begin(5U);

    for (uint8_t a = 0U; a < AIR_NODES; a++)
    {
        for (uint8_t b = 0U; b < a; b++)
        {
            air_link(a, b, ((a - b) == 1U) ? -100 : 0);
        }
    }

    for (uint8_t i = 1U; i <= last; i++)
    {
        set_relay(i, true);
        air_nodes[i].every_ms = LORA_LOOP_MS;
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(last), "far", 3U));

    for (uint32_t i = 1U; i <= 10U; i++)
    {
        air_run((LORA_LOOP_MS * 3U) + i);
        first = air_count;
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(last), "again", 5U));

        /* Without one packet too many, and none twice. */
        TEST_ASSERT_EQUAL_UINT32(first + (2U * last), air_count);
        air_run(LORA_LOOP_MS + 1U);
        TEST_ASSERT_EQUAL_UINT32(i + 1U, air_nodes[last].got_count);
        TEST_ASSERT_EQUAL_UINT8(relays, air_nodes[last].got[i].hops);
    }

#if (LORA_HOPS < 3U)
    /* One node further is too far. */
    TEST_ASSERT_EQUAL(LORA_ERR_NO_ANSWER, lora_send(NODE(last + 1U), "far", 3U));
#endif
}

/*****************************************************************************************************/
/**
 * @brief Two relays between the same nodes: the message comes out once.
 */
static void test_two_relays(void)
{
    lora_err_t err = LORA_ERR_NONE;
    uint32_t arrived = 0U;
    uint32_t failed = 0U;

    for (uint8_t linked = 0U; linked < 2U; linked++)
    {
        air_start();
        air_begin(4U);
        air_link(0U, 3U, 0);
        air_link(1U, 2U, (linked != 0U) ? AIR_RSSI : 0);
        set_relay(1U, true);
        set_relay(2U, true);

        for (uint8_t i = 0U; i < 20U; i++)
        {
            arrived = air_nodes[3].got_count;
            err     = lora_send(NODE(3U), &i, 1U);
            failed += (err != LORA_ERR_NONE) ? 1U : 0U;
            air_run(5000U);

            if (err == LORA_ERR_NONE)
            {
                TEST_ASSERT_EQUAL_UINT32(arrived + 1U, air_nodes[3].got_count);
                TEST_ASSERT_EQUAL_UINT8(i, air_nodes[3].got[arrived].data[0]);
            }
        }

        /* Those that do not hear each other choose the same place four times in a row now and then. */
        TEST_ASSERT_LESS_OR_EQUAL_UINT32((linked != 0U) ? 0U : 2U, failed);
        failed = 0U;
    }
}

/*****************************************************************************************************/
/**
 * @brief A relay leaves alone what arrived without it.
 */
static void test_relay_not_needed(void)
{
    air_begin(3U);
    set_relay(1U, true);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "near", 4U));
    air_run(LONG_MS / 10U);
    TEST_ASSERT_EQUAL_UINT32(FIRST, air_count);
    TEST_ASSERT_EQUAL_UINT8(0U, air_nodes[2].got[0].hops);

    /* The other node comes back to the library late. */
    air_nodes[2].every_ms = LORA_LOOP_MS;

    for (uint32_t i = 1U; i <= 10U; i++)
    {
        lora.priv.peers[0].hops = LORA_HOPS;
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "near", 4U));
        air_run((LONG_MS / 10U) + (i * 11U));
        TEST_ASSERT_EQUAL_UINT32(FIRST + (2U * i), air_count);
    }

    /* The second try may be answered by another way than the first, but not if there is no need. */
    lose_next(DATA, 2U, 1U);
    lora.priv.relay = false;
    set_relay(1U, false);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send_nb(NODE(2U), "near", 4U));
    air_run(lora_air_time_ms(4U) + 100U);
    set_relay(1U, true);

    while (lora_process() == LORA_ERR_BUSY)
    {
        osal_pause();
    }

    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_process());
    air_run(LONG_MS / 10U);
    TEST_ASSERT_EQUAL_UINT32(FIRST + 23U, air_count);
    TEST_ASSERT_EQUAL_HEX8(LORA_HOPS, air_packets[air_count - 1U].data[LORA_AT_HOPS]);
}

/*****************************************************************************************************/
/**
 * @brief To all, by relays: everybody gets it once, and every relay repeats it once.
 */
static void test_relay_all(void)
{
    air_begin(4U);
    set_relay(1U, true);
    set_relay(2U, true);
    set_relay(3U, true);

    for (uint32_t i = 1U; i <= 5U; i++)
    {
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(LORA_ALL, "all", 3U));
        air_run(LONG_MS / 4U);
        TEST_ASSERT_EQUAL_UINT32(4U * i, air_count);
        TEST_ASSERT_EQUAL_UINT32(i, air_nodes[1].got_count);
        TEST_ASSERT_EQUAL_UINT32(i, air_nodes[2].got_count);
        TEST_ASSERT_EQUAL_UINT32(i, air_nodes[3].got_count);
    }
}

/*****************************************************************************************************/
/**
 * @brief The way changes: a node goes where only a relay reaches it, and comes back.
 */
static void test_way_changes(void)
{
    uint32_t first = 0U;

    air_begin(3U);
    set_relay(1U, true);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "near", 4U));
    air_run(5000U);

    /* The first try goes where it was, the second one by all ways. */
    air_link(0U, 2U, 0);
    first = air_count;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "far", 3U));
    TEST_ASSERT_EQUAL_HEX8(0U, air_packets[first].data[LORA_AT_HOPS]);
    TEST_ASSERT_EQUAL_HEX8(LORA_HOPS, air_packets[first + 1U].data[LORA_AT_HOPS]);
    TEST_ASSERT_EQUAL_UINT32(2U, tries_of(first));

    first = air_count;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "far", 3U));
    TEST_ASSERT_EQUAL_UINT32(1U, tries_of(first));

    /* Back again: one message goes with a relay allowed, then none. */
    air_link(0U, 2U, AIR_RSSI);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "near", 4U));
    air_run(5000U);
    first = air_count;
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "near", 4U));
    TEST_ASSERT_EQUAL_HEX8(0U, air_packets[first].data[LORA_AT_HOPS]);
    TEST_ASSERT_EQUAL_UINT32(first + 2U, air_count);
    TEST_ASSERT_EQUAL_UINT32(5U, air_nodes[2].got_count);
}

/*****************************************************************************************************/
/**
 * @brief The answer gets lost behind the relay: the next try brings another one.
 */
static void test_relay_lost_answer(void)
{
    air_begin(3U);
    air_link(0U, 2U, 0);
    set_relay(1U, true);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "one", 3U));

    lose_next(ACK, 1U, 1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "two", 3U));
    lose_next(ACK, 0U, 2U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "three", 5U));
    lose_next(DATA, 2U, 1U);
    TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_send(NODE(2U), "four", 4U));
    air_run(5U);
    TEST_ASSERT_EQUAL_UINT32(4U, air_nodes[2].got_count);
}

#endif

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief The network: answers, tries, relays.
 */
void test_net(void)
{
    RUN_TEST(test_send);
    RUN_TEST(test_number);
    RUN_TEST(test_missing);
    RUN_TEST(test_lost);
    RUN_TEST(test_times);
#if (LORA_USE_KEY == 0)
    RUN_TEST(test_remembered);
#endif
    RUN_TEST(test_answer_first);
    RUN_TEST(test_answer_time);
#if (LORA_USE_KEY == 0) && (LORA_HOPS > 0U)
    RUN_TEST(test_answer_before_relay);
#endif
    RUN_TEST(test_order);
    RUN_TEST(test_after_taken);
    RUN_TEST(test_all);
    RUN_TEST(test_strange);
    RUN_TEST(test_inbox_full);
    RUN_TEST(test_both_ways);
    RUN_TEST(test_crowd);
    RUN_TEST(test_while_sending);
    RUN_TEST(test_one_at_a_time);
    RUN_TEST(test_sleep_after_answer);
    RUN_TEST(test_slow_node);
    RUN_TEST(test_quiet);
    RUN_TEST(test_numbers_wrap);
    RUN_TEST(test_many_nodes);
    RUN_TEST(test_all_with_all);
    RUN_TEST(test_relay);
#if (LORA_HOPS != 0U)
    RUN_TEST(test_chain);
    RUN_TEST(test_two_relays);
    RUN_TEST(test_relay_not_needed);
    RUN_TEST(test_relay_all);
    RUN_TEST(test_way_changes);
    RUN_TEST(test_relay_lost_answer);
#endif
}

#else

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Nothing: this build has no network.
 */
void test_net(void)
{
}

#endif /* LORA_USE_NETWORK */
