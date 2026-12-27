/**
 * @file        lora_net.c
 * @brief       The network of lora: answers, relays, and what is known of the other nodes.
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
#include <string.h>

#if (LORA_USE_NETWORK != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* In the list of packets that were here: this one is in the inbox. Every entry has bit 3 set, so
   none is 0, as an empty place is. */
#define LORA_SEEN_USED          0x08U
#define LORA_SEEN_DELIVERED     0x0BU

/* What a packet for this node is. */
#define LORA_DATA_NEW           0U
#define LORA_DATA_OLD           1U      /* It is in the inbox already.                  */
#define LORA_DATA_STRANGE       2U      /* Not from someone who knows the session.      */
#define LORA_DATA_BAD           3U

/* The bytes of a session, and how often one message may ask for a new one. */
#define LORA_SESSION_SIZE       4U
#define LORA_RENEWALS           3U

/* An answer without anything in it, and the longest one. */
#if (LORA_USE_KEY != 0)
#define LORA_ANSWER_SIZE        (LORA_HEADER_SIZE + LORA_SESSION_SIZE + LORA_TAG_SIZE)
#else
#define LORA_ANSWER_SIZE        LORA_HEADER_SIZE
#endif

/* What two ticks that are not in step may cost. */
#define LORA_SPARE_MS           20U

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static uint32_t       lora_net_places(uint8_t attempt);
static lora_peer_t*   lora_net_peer(uint8_t node);
static lora_packet_t* lora_net_place(void);
static bool           lora_net_seen(uint8_t mark, bool remember);
static void           lora_net_relay(uint8_t len);
static void           lora_net_data(uint8_t len, bool again, int16_t rssi, int8_t snr);
static uint8_t        lora_net_judge(const lora_peer_t *peer, uint8_t *len);
static void           lora_net_answer(uint8_t type, uint32_t session, uint8_t len);
static bool           lora_net_is_job(void);
static void           lora_net_ack(uint8_t len);
#if (LORA_USE_KEY != 0)
static void           lora_net_hello(uint8_t len);
#endif

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Repeat what other nodes send, so it reaches further, or stop that.
 *
 * @param[in] on  true to repeat. For nodes that are always on, at a good place.
 * @return LORA_ERR_NONE, LORA_ERR_INVALID before lora_init(), LORA_ERR_UNSUPPORTED with LORA_HOPS 0,
 *         or LORA_ERR_MUTEX.
 */
lora_err_t lora_set_relay(bool on)
{
    lora_err_t err = LORA_ERR_MUTEX;

    if (lora.priv.hspi == NULL)
    {
        err = LORA_ERR_INVALID;
    }
    else if (on && (LORA_HOPS == 0U))
    {
        /* No packet of this network asks for a relay. */
        err = LORA_ERR_UNSUPPORTED;
    }
    else if (osal_mutex_lock(&lora.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        lora.priv.relay = on;
        err = LORA_ERR_NONE;
        osal_mutex_unlock(&lora.priv.mutex);
    }
    else
    {
        /* It stays at LORA_ERR_MUTEX. */
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Make the packet of the message that goes out, in lora.priv.frame.
 *
 * @return Its length.
 */
uint8_t lora_net_frame(void)
{
    lora_job_t *job = &lora.priv.job;
    uint8_t *frame = lora.priv.frame;
    uint8_t len = (uint8_t)(LORA_HEADER_SIZE + job->len);
    const lora_peer_t *peer = NULL;

    /* The first try goes as far as the last message did. If that is not enough, the way is another
       one by now. */
    job->hops = LORA_HOPS;

    if (job->to != LORA_ALL)
    {
        peer = lora_net_peer(job->to);
        job->hops = (job->tries == 0U) ? peer->hops : LORA_HOPS;
    }

    frame[LORA_AT_NETWORK] = LORA_NETWORK;
    frame[LORA_AT_FLAGS]   = (uint8_t)(LORA_FLAG_DATA | LORA_FLAG_SECURE | (job->attempt << 4));
    frame[LORA_AT_TO]      = job->to;
    frame[LORA_AT_FROM]    = lora.priv.node;
    frame[LORA_AT_ID]      = LORA_BYTE(job->id, 0U);
    frame[LORA_AT_ID + 1U] = LORA_BYTE(job->id, 1U);
    frame[LORA_AT_HOPS]    = job->hops;
    memcpy(&frame[LORA_AT_DATA], job->data, job->len);
    job->attempt++;

#if (LORA_USE_KEY != 0)
    /* All nodes together have no session. A single one that did not give one yet will do so now. */
    len = lora_seal(frame, len, (peer != NULL) ? peer->out : 0U);
    job->tag = lora_number(&frame[len - LORA_TAG_SIZE]);
#endif

    return len;
}

/*****************************************************************************************************/
/**
 * @brief How long the answer to that packet may take.
 *
 * @return The time in milliseconds.
 */
uint32_t lora_net_answer_ms(void)
{
    uint32_t window = lora_window_ms();
    uint32_t check = window / LORA_WINDOW_PLACES;
    uint32_t quiet = lora_net_quiet_ms();
    uint32_t forth = lora_air_time_ms(lora.priv.job.len);
    uint32_t back = lora_packet_ms(LORA_ANSWER_SIZE);
    uint32_t places = lora_net_places((uint8_t)(lora.priv.job.attempt - 1U));

    /* Each relay leaves the time for an answer from nearer, then takes one of its places. */
    forth = ((forth + window) * places) + quiet + check + (3U * LORA_LOOP_MS);
    back  = ((back + window) * places) + check + (3U * LORA_LOOP_MS);

    /* And once somebody else may be on the air when the answer wants to go. */
    return (lora.priv.job.hops * (forth + back)) + quiet + window + LORA_LOOP_MS + LORA_SPARE_MS;
}

/*****************************************************************************************************/
/**
 * @brief How long to be quiet after a message for another node, so its answer gets through.
 *
 * @return The time in milliseconds.
 */
uint32_t lora_net_quiet_ms(void)
{
    /* That node may see the message one loop late, waits for another one, sees the end of that late,
       and the end of its look at the air as well. */
    return (4U * LORA_LOOP_MS) + (lora_window_ms() / LORA_WINDOW_PLACES) +
           lora_packet_ms(LORA_ANSWER_SIZE);
}

/*****************************************************************************************************/
/**
 * @brief Do what the packet in lora.priv.frame asks for.
 *
 * @param[in] len   Its bytes.
 * @param[in] rssi  How strong it was, in dBm.
 * @param[in] snr   How far above the noise, in dB.
 */
void lora_net_in(uint8_t len, int16_t rssi, int8_t snr)
{
    const uint8_t *frame = lora.priv.frame;
    uint8_t type = 0U;
    bool mine = false;
    bool again = false;

    if ((len >= LORA_HEADER_SIZE) && (frame[LORA_AT_NETWORK] == LORA_NETWORK) &&
        (frame[LORA_AT_FROM] != lora.priv.node))
    {
        type  = frame[LORA_AT_FLAGS] & LORA_FLAG_TYPE;
        mine  = (frame[LORA_AT_TO] == lora.priv.node);
        again = lora_net_seen((uint8_t)(frame[LORA_AT_FLAGS] | LORA_SEEN_USED), true);

        if (mine)
        {
            /* The others keep quiet now, so the next one goes to the node that sent this. Give it the
               time to come back to the library and listen. */
            lora.priv.hold_ms = LORA_LOOP_MS;
        }
        else if ((type != LORA_FLAG_ACK) && (frame[LORA_AT_TO] != LORA_ALL))
        {
            /* The answer to it follows, or the message once more. */
            lora.priv.hold_ms += lora_net_quiet_ms();
        }
        else
        {
            /* No answer follows. */
        }

        /* Before it is decrypted: a relay hands on what it got. */
        if (!mine && !again)
        {
            lora_net_relay(len);
        }

        if (mine || (frame[LORA_AT_TO] == LORA_ALL))
        {
            lora.data.rssi = rssi;
            lora.data.snr  = snr;
        }
        else
        {
            type = LORA_FLAG_TYPE;
        }

        /* A node with a key takes nothing without one, and the other way round. */
        if ((frame[LORA_AT_FLAGS] & LORA_FLAG_MODE) != LORA_FLAG_SECURE)
        {
            type = LORA_FLAG_TYPE;
        }

#if (LORA_USE_KEY != 0)
        if (!lora.priv.has_key)
        {
            type = LORA_FLAG_TYPE;
        }
#endif

        if (type == LORA_FLAG_DATA)
        {
            lora_net_data(len, again, rssi, snr);
        }
        else if ((type == LORA_FLAG_ACK) && lora_net_is_job())
        {
            lora_net_ack(len);
        }
#if (LORA_USE_KEY != 0)
        else if ((type == LORA_FLAG_HELLO) && lora_net_is_job())
        {
            lora_net_hello(len);
        }
#endif
        else
        {
            /* Nothing for this node. */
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
 * @brief Between how many places in time a relay chooses.
 *
 * @param[in] attempt  How often the message was sent before.
 * @return How many. Each is as long as the packet and the window together.
 */
static uint32_t lora_net_places(uint8_t attempt)
{
    return (attempt == 0U) ? 2U : 4U;
}

/*****************************************************************************************************/
/**
 * @brief Find what is known of a node, and put it at the front. The one at the end is forgotten first.
 *
 * @param[in] node  Its number.
 * @return It. For a node that is new, with the most relays and no session.
 */
static lora_peer_t* lora_net_peer(uint8_t node)
{
    lora_peer_t *peers = lora.priv.peers;
    lora_peer_t peer;
    uint32_t place = 0U;

    while (((place + 1U) < LORA_PEERS) && (!peers[place].known || (peers[place].node != node)))
    {
        place++;
    }

    peer = peers[place];

    if (!peer.known || (peer.node != node))
    {
        memset(&peer, 0, sizeof(peer));
        peer.known = true;
        peer.node  = node;
        peer.hops  = LORA_HOPS;
    }

    memmove(&peers[1], &peers[0], place * sizeof(peers[0]));
    peers[0] = peer;

    return &peers[0];
}

/*****************************************************************************************************/
/**
 * @brief Find a free place for a packet that has to go out.
 *
 * @return It, or NULL if there is none.
 */
static lora_packet_t* lora_net_place(void)
{
    lora_packet_t *place = NULL;

    for (uint32_t i = 0U; i < LORA_OUTBOX; i++)
    {
        if (lora.priv.outbox[i].len == 0U)
        {
            place = &lora.priv.outbox[i];
        }
    }

    return place;
}

/*****************************************************************************************************/
/**
 * @brief Was the packet in lora.priv.frame here already?
 *
 * @param[in] mark      Its flags with LORA_SEEN_USED, or LORA_SEEN_DELIVERED.
 * @param[in] remember  true to note that it was, from now on.
 * @return true if so.
 */
static bool lora_net_seen(uint8_t mark, bool remember)
{
    const uint8_t *frame = lora.priv.frame;
    uint32_t key = ((uint32_t)frame[LORA_AT_FROM] << 24) | ((uint32_t)frame[LORA_AT_ID + 1U] << 16) |
                   ((uint32_t)frame[LORA_AT_ID] << 8) | mark;
    bool seen = false;

    for (uint32_t i = 0U; i < LORA_SEEN; i++)
    {
        seen = seen || (lora.priv.seen[i] == key);
    }

    if (remember && !seen)
    {
        lora.priv.seen[lora.priv.seen_next] = key;
        lora.priv.seen_next = (uint8_t)((lora.priv.seen_next + 1U) % LORA_SEEN);
    }

    return seen;
}

/*****************************************************************************************************/
/**
 * @brief If this node is a relay, put the packet in lora.priv.frame into the outbox.
 *
 * @param[in] len  Its bytes.
 */
static void lora_net_relay(uint8_t len)
{
    const uint8_t *frame = lora.priv.frame;
    uint8_t used = frame[LORA_AT_HOPS] >> 4;
    uint8_t allowed = frame[LORA_AT_HOPS] & 0x0FU;
    bool on = lora.priv.relay && (used < allowed);
    lora_packet_t *packet = NULL;

    if ((frame[LORA_AT_FLAGS] & LORA_FLAG_TYPE) != LORA_FLAG_DATA)
    {
        /* The message this is the answer to has arrived without this relay. So will the answer. */
        for (uint32_t i = 0U; i < LORA_OUTBOX; i++)
        {
            packet = &lora.priv.outbox[i];

            if ((packet->len != 0U) &&
                ((packet->frame[LORA_AT_FLAGS] & LORA_FLAG_TYPE) == LORA_FLAG_DATA) &&
                (packet->frame[LORA_AT_FROM] == frame[LORA_AT_TO]) &&
                (packet->frame[LORA_AT_TO] == frame[LORA_AT_FROM]) &&
                (memcmp(&packet->frame[LORA_AT_ID], &frame[LORA_AT_ID], 2U) == 0))
            {
                packet->len = 0U;
                on = false;
            }
        }
    }

    packet = on ? lora_net_place() : NULL;

    if (packet != NULL)
    {
        memcpy(packet->frame, frame, len);
        packet->frame[LORA_AT_HOPS] = (uint8_t)(((used + 1U) << 4) | allowed);
        packet->len    = len;
        packet->urgent = false;
        packet->since  = HAL_GetTick();

        /* Two relays that do not hear each other must not send at the same time. */
        lora.priv.hold_ms += lora_random(lora_net_places(frame[LORA_AT_FLAGS] >> 4)) *
                             (lora_packet_ms(len) + lora_window_ms());
    }
}

/*****************************************************************************************************/
/**
 * @brief Take a message for this node or for all, and answer it.
 *
 * @param[in] len    The bytes of the packet.
 * @param[in] again  The same packet was here already, by another way.
 * @param[in] rssi   How strong it was, in dBm.
 * @param[in] snr    How far above the noise, in dB.
 */
static void lora_net_data(uint8_t len, bool again, int16_t rssi, int8_t snr)
{
    const uint8_t *frame = lora.priv.frame;
    bool mine = (frame[LORA_AT_TO] != LORA_ALL);
    lora_peer_t *peer = lora_net_peer(frame[LORA_AT_FROM]);
    uint8_t size = (uint8_t)(len - LORA_TAG_SIZE);
    uint8_t what = lora_net_judge(peer, &len);
    uint32_t session = 0U;
    bool taken = false;
    lora_message_t about = { rssi, snr, frame[LORA_AT_FROM], frame[LORA_AT_TO],
                             frame[LORA_AT_HOPS] >> 4, (uint8_t)(len - LORA_HEADER_SIZE), { 0U } };

    peer->hops = about.hops;

#if (LORA_USE_KEY != 0)
    session = peer->in;
#endif

    /* With a full inbox it stays unanswered, and comes again when there may be room. */
    if (what == LORA_DATA_NEW)
    {
        taken = lora_deliver(&about, &frame[LORA_AT_DATA]);
    }

#if (LORA_USE_KEY != 0)
    /* From here on a message with a lower number is an old one, in this session. */
    if (mine && (taken || ((what == LORA_DATA_OLD) && peer->fresh)))
    {
        peer->last  = (uint16_t)(frame[LORA_AT_ID] | ((uint16_t)frame[LORA_AT_ID + 1U] << 8));
        peer->first = peer->fresh ? peer->last : peer->first;
        peer->fresh = false;
    }
#endif

    if (taken)
    {
        (void)lora_net_seen(LORA_SEEN_DELIVERED, true);

        if (mine)
        {
            lora_net_answer(LORA_FLAG_ACK, session, size);
        }
    }
    else if ((what == LORA_DATA_OLD) && mine && !again)
    {
        /* The answer got lost. */
        lora_net_answer(LORA_FLAG_ACK, session, size);
    }
#if (LORA_USE_KEY != 0)
    else if ((what == LORA_DATA_STRANGE) && !again)
    {
        /* Whoever records packets and sends them again cannot answer with a session made just now.
           While nobody did, it stays the same one, for its number may be on the way. */
        if (!peer->fresh)
        {
            peer->in    = lora_session();
            peer->fresh = true;
        }

        lora_net_answer(LORA_FLAG_HELLO, peer->in, size);
    }
#endif
    else
    {
        /* A second copy, or not to be trusted. */
    }
}

/*****************************************************************************************************/
/**
 * @brief Decrypt a message, and find out whether it is new.
 *
 * @param[in]     peer  The node that sent it.
 * @param[in,out] len   The bytes of the packet, then those without its tag.
 * @return A LORA_DATA_ value.
 */
static uint8_t lora_net_judge(const lora_peer_t *peer, uint8_t *len)
{
    uint8_t what = lora_net_seen(LORA_SEEN_DELIVERED, false) ? LORA_DATA_OLD : LORA_DATA_NEW;

#if (LORA_USE_KEY != 0)
    const uint8_t *frame = lora.priv.frame;
    uint16_t id = (uint16_t)(frame[LORA_AT_ID] | ((uint16_t)frame[LORA_AT_ID + 1U] << 8));
    uint16_t ahead = (uint16_t)(id - peer->first);
    uint16_t done = (uint16_t)(peer->last - peer->first);

    if (*len < (LORA_HEADER_SIZE + LORA_TAG_SIZE))
    {
        what = LORA_DATA_BAD;
    }
    else if (frame[LORA_AT_TO] == LORA_ALL)
    {
        what = lora_open(lora.priv.frame, len, 0U) ? what : LORA_DATA_BAD;
    }
    else if ((peer->in == 0U) || !lora_open(lora.priv.frame, len, peer->in))
    {
        what = LORA_DATA_STRANGE;
    }
    else if (peer->fresh)
    {
        /* The first one in this session. It is old if it was taken in the session before, and only
           its answer got lost. */
    }
    else if (ahead >= 0x8000U)
    {
        /* The numbers begin again after 65536 messages. The session must not. */
        what = LORA_DATA_STRANGE;
    }
    else
    {
        what = (ahead > done) ? LORA_DATA_NEW : LORA_DATA_OLD;
    }
#else
    (void)peer;
    (void)len;
#endif

    return what;
}

/*****************************************************************************************************/
/**
 * @brief Answer the message in lora.priv.frame.
 *
 * @param[in] type     LORA_FLAG_ACK or LORA_FLAG_HELLO.
 * @param[in] session  The one it was sent in, or the new one. Not used without a key.
 * @param[in] size     The bytes of the message without its tag. Not used without a key.
 */
static void lora_net_answer(uint8_t type, uint32_t session, uint8_t size)
{
    const uint8_t *frame = lora.priv.frame;
    uint8_t attempt = frame[LORA_AT_FLAGS] & LORA_FLAG_ATTEMPT;
    lora_packet_t *packet = lora_net_place();
    uint8_t len = LORA_HEADER_SIZE;

    if (packet != NULL)
    {
        packet->frame[LORA_AT_NETWORK] = LORA_NETWORK;
        packet->frame[LORA_AT_FLAGS]   = (uint8_t)(type | LORA_FLAG_SECURE | attempt);
        packet->frame[LORA_AT_TO]      = frame[LORA_AT_FROM];
        packet->frame[LORA_AT_FROM]    = lora.priv.node;
        packet->frame[LORA_AT_ID]      = frame[LORA_AT_ID];
        packet->frame[LORA_AT_ID + 1U] = frame[LORA_AT_ID + 1U];

        /* The first try is answered the way it came. If that got lost, take any it could have. */
        packet->frame[LORA_AT_HOPS] = (attempt == 0U) ? (frame[LORA_AT_HOPS] >> 4)
                                                      : (frame[LORA_AT_HOPS] & 0x0FU);

#if (LORA_USE_KEY != 0)
        if (type == LORA_FLAG_HELLO)
        {
            for (uint8_t i = 0U; i < LORA_SESSION_SIZE; i++)
            {
                packet->frame[len] = LORA_BYTE(session, i);
                len++;
            }

            session = 0U;
        }

        /* With the tag of the message in it, so nobody can keep an answer and use it for another. */
        len = lora_seal(packet->frame, len, session ^ lora_number(&frame[size]));
#else
        (void)session;
        (void)size;
#endif

        packet->len    = len;
        packet->urgent = true;
        packet->since  = HAL_GetTick();
    }
}

/*****************************************************************************************************/
/**
 * @brief Is the packet in lora.priv.frame an answer to the message that goes out?
 *
 * @return true if so.
 */
static bool lora_net_is_job(void)
{
    const lora_job_t *job = &lora.priv.job;
    const uint8_t *frame = lora.priv.frame;

    return (job->state != LORA_JOB_NONE) && (job->to == frame[LORA_AT_FROM]) &&
           (LORA_BYTE(job->id, 0U) == frame[LORA_AT_ID]) &&
           (LORA_BYTE(job->id, 1U) == frame[LORA_AT_ID + 1U]);
}

/*****************************************************************************************************/
/**
 * @brief The other node has the message.
 *
 * @param[in] len  The bytes of the packet.
 */
static void lora_net_ack(uint8_t len)
{
    lora_peer_t *peer = lora_net_peer(lora.priv.frame[LORA_AT_FROM]);

#if (LORA_USE_KEY != 0)
    if ((peer->out != 0U) && lora_open(lora.priv.frame, &len, peer->out ^ lora.priv.job.tag))
#else
    (void)len;
#endif
    {
        peer->hops = lora.priv.frame[LORA_AT_HOPS] >> 4;
        lora_job_end(LORA_ERR_NONE);
    }
}

#if (LORA_USE_KEY != 0)
/*****************************************************************************************************/
/**
 * @brief The other node wants the message in a new session.
 *
 * @param[in] len  The bytes of the packet.
 */
static void lora_net_hello(uint8_t len)
{
    lora_job_t *job = &lora.priv.job;
    const uint8_t *data = &lora.priv.frame[LORA_AT_DATA];
    lora_peer_t *peer = NULL;

    if (lora_open(lora.priv.frame, &len, job->tag) &&
        (len == (LORA_HEADER_SIZE + LORA_SESSION_SIZE)) && (job->renewals < LORA_RENEWALS))
    {
        peer = lora_net_peer(lora.priv.frame[LORA_AT_FROM]);
        peer->hops = lora.priv.frame[LORA_AT_HOPS] >> 4;
        peer->out  = lora_number(data);

        /* This is not one more try: the other node is there. */
        job->renewals++;
        job->state = LORA_JOB_READY;
        job->due   = HAL_GetTick();
    }
}

#endif
#endif /* LORA_USE_NETWORK */
