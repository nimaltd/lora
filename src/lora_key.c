/**
 * @file        lora_key.c
 * @brief       The encryption of lora: AES-128, and a tag that proves each message.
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

#if (LORA_USE_KEY != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define LORA_AES_ROUNDS         10U

/*
 * ****************************************************************************************************
 * Constants
 * ****************************************************************************************************
*/

/* The S-box of AES, from FIPS 197. */
static const uint8_t lora_sbox[256] =
{
    0x63U, 0x7CU, 0x77U, 0x7BU, 0xF2U, 0x6BU, 0x6FU, 0xC5U, 0x30U, 0x01U, 0x67U, 0x2BU,
    0xFEU, 0xD7U, 0xABU, 0x76U, 0xCAU, 0x82U, 0xC9U, 0x7DU, 0xFAU, 0x59U, 0x47U, 0xF0U,
    0xADU, 0xD4U, 0xA2U, 0xAFU, 0x9CU, 0xA4U, 0x72U, 0xC0U, 0xB7U, 0xFDU, 0x93U, 0x26U,
    0x36U, 0x3FU, 0xF7U, 0xCCU, 0x34U, 0xA5U, 0xE5U, 0xF1U, 0x71U, 0xD8U, 0x31U, 0x15U,
    0x04U, 0xC7U, 0x23U, 0xC3U, 0x18U, 0x96U, 0x05U, 0x9AU, 0x07U, 0x12U, 0x80U, 0xE2U,
    0xEBU, 0x27U, 0xB2U, 0x75U, 0x09U, 0x83U, 0x2CU, 0x1AU, 0x1BU, 0x6EU, 0x5AU, 0xA0U,
    0x52U, 0x3BU, 0xD6U, 0xB3U, 0x29U, 0xE3U, 0x2FU, 0x84U, 0x53U, 0xD1U, 0x00U, 0xEDU,
    0x20U, 0xFCU, 0xB1U, 0x5BU, 0x6AU, 0xCBU, 0xBEU, 0x39U, 0x4AU, 0x4CU, 0x58U, 0xCFU,
    0xD0U, 0xEFU, 0xAAU, 0xFBU, 0x43U, 0x4DU, 0x33U, 0x85U, 0x45U, 0xF9U, 0x02U, 0x7FU,
    0x50U, 0x3CU, 0x9FU, 0xA8U, 0x51U, 0xA3U, 0x40U, 0x8FU, 0x92U, 0x9DU, 0x38U, 0xF5U,
    0xBCU, 0xB6U, 0xDAU, 0x21U, 0x10U, 0xFFU, 0xF3U, 0xD2U, 0xCDU, 0x0CU, 0x13U, 0xECU,
    0x5FU, 0x97U, 0x44U, 0x17U, 0xC4U, 0xA7U, 0x7EU, 0x3DU, 0x64U, 0x5DU, 0x19U, 0x73U,
    0x60U, 0x81U, 0x4FU, 0xDCU, 0x22U, 0x2AU, 0x90U, 0x88U, 0x46U, 0xEEU, 0xB8U, 0x14U,
    0xDEU, 0x5EU, 0x0BU, 0xDBU, 0xE0U, 0x32U, 0x3AU, 0x0AU, 0x49U, 0x06U, 0x24U, 0x5CU,
    0xC2U, 0xD3U, 0xACU, 0x62U, 0x91U, 0x95U, 0xE4U, 0x79U, 0xE7U, 0xC8U, 0x37U, 0x6DU,
    0x8DU, 0xD5U, 0x4EU, 0xA9U, 0x6CU, 0x56U, 0xF4U, 0xEAU, 0x65U, 0x7AU, 0xAEU, 0x08U,
    0xBAU, 0x78U, 0x25U, 0x2EU, 0x1CU, 0xA6U, 0xB4U, 0xC6U, 0xE8U, 0xDDU, 0x74U, 0x1FU,
    0x4BU, 0xBDU, 0x8BU, 0x8AU, 0x70U, 0x3EU, 0xB5U, 0x66U, 0x48U, 0x03U, 0xF6U, 0x0EU,
    0x61U, 0x35U, 0x57U, 0xB9U, 0x86U, 0xC1U, 0x1DU, 0x9EU, 0xE1U, 0xF8U, 0x98U, 0x11U,
    0x69U, 0xD9U, 0x8EU, 0x94U, 0x9BU, 0x1EU, 0x87U, 0xE9U, 0xCEU, 0x55U, 0x28U, 0xDFU,
    0x8CU, 0xA1U, 0x89U, 0x0DU, 0xBFU, 0xE6U, 0x42U, 0x68U, 0x41U, 0x99U, 0x2DU, 0x0FU,
    0xB0U, 0x54U, 0xBBU, 0x16U,
};

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static uint8_t lora_double(uint8_t value);
static void    lora_aes_mix(uint8_t block[LORA_KEY_SIZE]);
static void    lora_proof(const uint8_t *frame, uint8_t len, uint32_t session,
                          uint8_t proof[LORA_KEY_SIZE]);
static void    lora_hide(uint8_t *data, uint32_t len, const uint8_t *tag);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Set the key. Nothing is sent or received before that. After lora_init().
 *
 * @param[in] key  16 bytes, the same in all nodes. Random ones, not a word.
 * @return LORA_ERR_NONE, LORA_ERR_INVALID before lora_init(), or LORA_ERR_MUTEX.
 */
lora_err_t lora_set_key(const uint8_t key[LORA_KEY_SIZE])
{
    lora_err_t err = LORA_ERR_MUTEX;

    assert_param(key != NULL);

    if (lora.priv.hspi == NULL)
    {
        err = LORA_ERR_INVALID;
    }
    else if (osal_mutex_lock(&lora.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        /* One key for each of the two jobs, both made from this one. */
        memset(lora.priv.key_tag, 0, LORA_KEY_SIZE);
        memset(lora.priv.key_data, 0, LORA_KEY_SIZE);
        lora.priv.key_tag[0]  = 1U;
        lora.priv.key_data[0] = 2U;
        lora_aes(key, lora.priv.key_tag);
        lora_aes(key, lora.priv.key_data);
        lora.priv.has_key = true;

        /* Their sessions belong to the key before. */
        memset(lora.priv.peers, 0, sizeof(lora.priv.peers));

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
 * @brief AES-128: encrypt one block where it is.
 *
 * @param[in]     key    The key.
 * @param[in,out] block  The block.
 */
void lora_aes(const uint8_t key[LORA_KEY_SIZE], uint8_t block[LORA_KEY_SIZE])
{
    uint8_t round_key[LORA_KEY_SIZE];
    uint8_t old[LORA_KEY_SIZE];
    uint8_t constant = 1U;

    memcpy(round_key, key, LORA_KEY_SIZE);

    for (uint8_t round = 0U; round < LORA_AES_ROUNDS; round++)
    {
        for (uint8_t i = 0U; i < LORA_KEY_SIZE; i++)
        {
            old[i] = lora_sbox[block[i] ^ round_key[i]];
        }

        /* The block is four columns of four bytes. Row n moves n columns to the left. */
        for (uint8_t i = 0U; i < LORA_KEY_SIZE; i++)
        {
            block[i] = old[(i + (4U * (i % 4U))) % LORA_KEY_SIZE];
        }

        if (round < (LORA_AES_ROUNDS - 1U))
        {
            lora_aes_mix(block);
        }

        /* The key of the next round: each byte takes in the one four places before it, and the
           first four the last column, turned by one byte. */
        for (uint8_t i = 0U; i < 4U; i++)
        {
            round_key[i] ^= lora_sbox[round_key[12U + ((i + 1U) % 4U)]];
        }

        round_key[0] ^= constant;
        constant = lora_double(constant);

        for (uint8_t i = 4U; i < LORA_KEY_SIZE; i++)
        {
            round_key[i] ^= round_key[i - 4U];
        }
    }

    for (uint8_t i = 0U; i < LORA_KEY_SIZE; i++)
    {
        block[i] ^= round_key[i];
    }
}

/*****************************************************************************************************/
/**
 * @brief Make a session, for a node to prove that it sends now and not some recorder.
 *
 * @return A random number, never 0.
 */
uint32_t lora_session(void)
{
    uint8_t block[LORA_KEY_SIZE] = { 3U };
    uint32_t random = 0U;
    uint32_t session = 0U;

    /* The key hides what the random numbers of this node are. */
    for (uint8_t i = 4U; i < LORA_KEY_SIZE; i += 4U)
    {
        (void)lora_random(1U);
        random = lora.priv.noise;
        memcpy(&block[i], &random, 4U);
    }

    lora_aes(lora.priv.key_tag, block);
    memcpy(&session, block, 4U);

    return (session != 0U) ? session : 1U;
}

/*****************************************************************************************************/
/**
 * @brief Encrypt a packet and put its tag after it.
 *
 * @param[in,out] frame    The packet, with 8 bytes of room after it.
 * @param[in]     len      Its bytes.
 * @param[in]     session  The session, or 0 for none.
 * @return The new length.
 */
uint8_t lora_seal(uint8_t *frame, uint8_t len, uint32_t session)
{
    uint8_t proof[LORA_KEY_SIZE];

    lora_proof(frame, len, session, proof);
    memcpy(&frame[len], proof, LORA_TAG_SIZE);

    /* The tag is another one for every message, which makes it a good start for the counter. */
    lora_hide(&frame[LORA_AT_DATA], (uint32_t)len - LORA_AT_DATA, &frame[len]);

    return (uint8_t)(len + LORA_TAG_SIZE);
}

/*****************************************************************************************************/
/**
 * @brief Decrypt a packet, and check that it is from someone with the key.
 *
 * @param[in,out] frame    The packet. If the check fails, its data is of no use any more.
 * @param[in,out] len      Its bytes, then those without the tag.
 * @param[in]     session  The session, or 0 for none.
 * @return true if all is well.
 */
bool lora_open(uint8_t *frame, uint8_t *len, uint32_t session)
{
    uint8_t proof[LORA_KEY_SIZE];
    uint8_t different = 1U;
    uint8_t rest = 0U;

    if (*len >= (LORA_HEADER_SIZE + LORA_TAG_SIZE))
    {
        rest = (uint8_t)(*len - LORA_TAG_SIZE);
        lora_hide(&frame[LORA_AT_DATA], (uint32_t)rest - LORA_AT_DATA, &frame[rest]);
        lora_proof(frame, rest, session, proof);
        different = 0U;

        /* All bytes, always: the time it takes must not tell how many were right. */
        for (uint8_t i = 0U; i < LORA_TAG_SIZE; i++)
        {
            different |= proof[i] ^ frame[rest + i];
        }
    }

    if (different == 0U)
    {
        *len = rest;
    }

    return different == 0U;
}

/*****************************************************************************************************/
/**
 * @brief Four bytes of a packet as a number, the lowest one first.
 *
 * @param[in] bytes  The first of them.
 * @return The number.
 */
uint32_t lora_number(const uint8_t *bytes)
{
    return bytes[0] | ((uint32_t)bytes[1] << 8) | ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Multiply by two in the field of AES.
 *
 * @param[in] value  The number.
 * @return The result.
 */
static uint8_t lora_double(uint8_t value)
{
    return (uint8_t)((value << 1) ^ (((value & 0x80U) != 0U) ? 0x1BU : 0U));
}

/*****************************************************************************************************/
/**
 * @brief Mix the four bytes of each column.
 *
 * @param[in,out] block  The block.
 */
static void lora_aes_mix(uint8_t block[LORA_KEY_SIZE])
{
    uint8_t old[4] = { 0U };
    uint8_t all = 0U;

    for (uint8_t column = 0U; column < LORA_KEY_SIZE; column += 4U)
    {
        memcpy(old, &block[column], 4U);
        all = old[0] ^ old[1] ^ old[2] ^ old[3];

        for (uint8_t i = 0U; i < 4U; i++)
        {
            block[column + i] = (uint8_t)(old[i] ^ all ^ lora_double(old[i] ^ old[(i + 1U) % 4U]));
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Calculate the proof of a packet: a CBC-MAC over who, to whom, which one, and the data.
 *
 * @param[in]  frame    The packet, not encrypted.
 * @param[in]  len      Its bytes, without a tag.
 * @param[in]  session  The session, or 0 for none.
 * @param[out] proof    The result. Its first 8 bytes are the tag.
 */
static void lora_proof(const uint8_t *frame, uint8_t len, uint32_t session,
                       uint8_t proof[LORA_KEY_SIZE])
{
    memset(proof, 0, LORA_KEY_SIZE);

    /* The length is in the first block, so no message can be made longer. How often it was sent
       and by how many relays is not in: that changes on the way. */
    memcpy(proof, frame, LORA_AT_HOPS);
    proof[LORA_AT_FLAGS] &= 0x07U;
    proof[6] = len;

    for (uint8_t i = 0U; i < 4U; i++)
    {
        proof[8U + i] = LORA_BYTE(session, i);
    }

    lora_aes(lora.priv.key_tag, proof);

    for (uint32_t i = LORA_AT_DATA; i < len; i++)
    {
        proof[(i - LORA_AT_DATA) % LORA_KEY_SIZE] ^= frame[i];

        if (((((i - LORA_AT_DATA) % LORA_KEY_SIZE) + 1U) == LORA_KEY_SIZE) || ((i + 1U) == len))
        {
            lora_aes(lora.priv.key_tag, proof);
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Encrypt or decrypt data: AES in counter mode, which is the same both ways.
 *
 * @param[in,out] data  The data.
 * @param[in]     len   Its bytes.
 * @param[in]     tag   The tag of the packet, where the counter starts.
 */
static void lora_hide(uint8_t *data, uint32_t len, const uint8_t *tag)
{
    uint8_t block[LORA_KEY_SIZE] = { 0U };

    for (uint32_t i = 0U; i < len; i++)
    {
        if ((i % LORA_KEY_SIZE) == 0U)
        {
            memset(block, 0, LORA_KEY_SIZE);
            memcpy(block, tag, LORA_TAG_SIZE);
            block[LORA_KEY_SIZE - 1U] = (uint8_t)(i / LORA_KEY_SIZE);
            lora_aes(lora.priv.key_data, block);
        }

        data[i] ^= block[i % LORA_KEY_SIZE];
    }
}

#endif /* LORA_USE_KEY */
