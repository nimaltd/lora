/**
 * @file        fake_air.c
 * @brief       The air of the tests, the clock, the HAL and osal.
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
#include "unity.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

/* The SPI of whichever node runs now. */
SPI_HandleTypeDef LORA_SPI;

air_node_t   air_nodes[AIR_NODES];
air_packet_t air_packets[AIR_PACKETS];
uint32_t     air_count;
uint64_t     air_now;
uint8_t      air_node;
int16_t      air_rssi[AIR_NODES][AIR_NODES];
bool         (*air_gets)(const air_packet_t *packet, uint8_t node);
osal_err_t   air_create_err;
osal_err_t   air_lock_err;
uint32_t     air_lock_after;
uint32_t     air_pause_us;
uint32_t     air_pauses;
void         (*air_thread)(void);

/* How many apps run inside each other, and the noise. */
static uint32_t air_depth;

/* air_thread runs. */
static bool air_inside;

/* All packets before this one are over. */
static uint32_t air_first;
static uint32_t air_random;

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static void    air_move(uint64_t us);
static void    air_update(void);
static void    air_preamble(uint32_t index);
static void    air_header(uint32_t index);
static void    air_over(uint32_t index);
static bool    air_fits(const chip_radio_t *a, const chip_radio_t *b);
static bool    air_disturbed(uint32_t index, uint8_t node);
static void    air_apps(void);
static chip_t* air_chip(void);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Begin anew: all nodes with a new chip, in reach of each other, and none is set up.
 */
void air_start(void)
{
    memset(air_nodes, 0, sizeof(air_nodes));
    memset(&lora, 0, sizeof(lora));
    air_count      = 0U;
    air_now        = 5000000U;
    air_node       = AIR_NOBODY;
    air_gets       = NULL;
    air_create_err = OSAL_ERR_NONE;
    air_lock_err   = OSAL_ERR_NONE;
    air_lock_after = 0U;
    air_pause_us   = AIR_PAUSE_US;
    air_pauses     = 0U;
    air_thread     = NULL;
    air_inside     = false;
    air_depth      = 0U;
    air_first      = 0U;
    air_random     = 12345U;

    LORA_SPI.Init.Mode        = SPI_MODE_MASTER;
    LORA_SPI.Init.Direction   = SPI_DIRECTION_2LINES;
    LORA_SPI.Init.DataSize    = SPI_DATASIZE_8BIT;
    LORA_SPI.Init.CLKPolarity = SPI_POLARITY_LOW;
    LORA_SPI.Init.CLKPhase    = SPI_PHASE_1EDGE;

    for (uint8_t i = 0U; i < AIR_NODES; i++)
    {
        air_nodes[i].chip.node = i;
        air_nodes[i].chip.version = 0U;
#if (LORA_TCXO_MV != 0)
        air_nodes[i].chip.needs_mv = LORA_TCXO_MV;
#endif
        air_nodes[i].every_ms = 1U;
        air_nodes[i].ticks = 0xFFFFFFFFU - (20000U * i);
        chip_power_on(&air_nodes[i].chip);

        for (uint8_t j = 0U; j < AIR_NODES; j++)
        {
            air_rssi[i][j] = (i != j) ? AIR_RSSI : 0;
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief From now on the library is the one of that node.
 *
 * @param[in] node  The node, or AIR_NOBODY.
 */
void air_on(uint8_t node)
{
    if (node == air_node)
    {
        return;
    }

    if (air_node != AIR_NOBODY)
    {
        air_nodes[air_node].lora = lora;
    }

    air_node = node;

    if (air_node != AIR_NOBODY)
    {
        lora = air_nodes[air_node].lora;
    }
}

/*****************************************************************************************************/
/**
 * @brief Set up nodes 0 to count - 1. All but node 0 run air_receive() each millisecond.
 *
 * @param[in] count  How many.
 */
void air_begin(uint8_t count)
{
#if (LORA_USE_KEY != 0)
    static const uint8_t key[LORA_KEY_SIZE + 1U] = "sixteen letters!";
#endif

    for (uint8_t i = 0U; i < count; i++)
    {
        /* Its number is not its place, so a mix up of the two shows. */
        air_on(i);
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_init((uint8_t)(10U + i)));
#if (LORA_USE_KEY != 0)
        TEST_ASSERT_EQUAL(LORA_ERR_NONE, lora_set_key(key));
#endif
        air_nodes[i].app = (i != 0U) ? air_receive : NULL;
    }

    air_on(0U);
    air_nodes[0].app = NULL;
}

/*****************************************************************************************************/
/**
 * @brief How strong two nodes hear each other.
 *
 * @param[in] a     One of them.
 * @param[in] b     The other one.
 * @param[in] rssi  In dBm, or 0 if they do not.
 */
void air_link(uint8_t a, uint8_t b, int16_t rssi)
{
    air_rssi[a][b] = rssi;
    air_rssi[b][a] = rssi;
}

/*****************************************************************************************************/
/**
 * @brief Let time go on.
 *
 * @param[in] ms  How long.
 */
void air_run(uint32_t ms)
{
    air_move((uint64_t)ms * 1000U);
}

/*****************************************************************************************************/
/**
 * @brief What a node does all the time: take the messages that come in, into got.
 */
void air_receive(void)
{
    air_node_t *node = &air_nodes[air_node];

    while ((node->got_count < AIR_GOT) &&
           (lora_receive(&node->got[node->got_count], 0U) == LORA_ERR_NONE))
    {
        node->got_count++;
    }
}

/*****************************************************************************************************/
/**
 * @brief Is somebody on the air that the node hears, on the frequency its chip is set to?
 *
 * @param[in] node  The node.
 * @param[in] from  The begin of the time it looks, in us.
 * @param[in] to    The end of it.
 * @return true if so, for one symbol at least.
 */
bool air_is_taken(uint8_t node, uint64_t from, uint64_t to)
{
    const chip_radio_t *radio = &air_nodes[node].chip.radio;
    uint64_t symbol = (uint64_t)air_symbol_us(radio);
    bool taken = false;

    for (uint32_t i = (air_count > 40U) ? (air_count - 40U) : 0U; i < air_count; i++)
    {
        const air_packet_t *packet = &air_packets[i];

        taken = taken || ((air_rssi[packet->from][node] != 0) && air_fits(&packet->radio, radio) &&
                          ((packet->start + symbol) < to) && (packet->end > (from + symbol)));
    }

    return taken;
}

/*****************************************************************************************************/
/**
 * @brief The chip of a node begins to send.
 *
 * @param[in] node  The node.
 * @param[in] data  The bytes.
 * @param[in] len   How many.
 * @return When it is over, in us.
 */
uint64_t air_send(uint8_t node, const uint8_t *data, uint8_t len)
{
    air_packet_t *packet = &air_packets[air_count];

    TEST_ASSERT_LESS_THAN_UINT32_MESSAGE(AIR_PACKETS, air_count, "too many packets for the tests");
    memset(packet, 0, sizeof(*packet));
    packet->from   = node;
    packet->len    = len;
    packet->radio  = air_nodes[node].chip.radio;
    packet->start  = air_now + 100U;
    packet->header = packet->start + (uint64_t)(air_symbol_us(&packet->radio) *
                                                (packet->radio.preamble + 4.25 + 8.0));
    packet->end    = packet->start + (uint64_t)air_time_us(&packet->radio, len);
    memcpy(packet->data, data, len);
    air_count++;

    return packet->end;
}

/*****************************************************************************************************/
/**
 * @brief How long a symbol is.
 *
 * @param[in] radio  How the radio is set.
 * @return The time in us.
 */
double air_symbol_us(const chip_radio_t *radio)
{
    return ldexp(1000000.0, radio->spreading) / radio->bandwidth;
}

/*****************************************************************************************************/
/**
 * @brief How long a packet is on the air. From the formula of the datasheets.
 *
 * @param[in] radio  How the radio is set.
 * @param[in] len    The bytes of the packet.
 * @return The time in us.
 */
double air_time_us(const chip_radio_t *radio, uint8_t len)
{
    double top = (8.0 * len) - (4.0 * radio->spreading) + 28.0 + (radio->crc ? 16.0 : 0.0) -
                 (radio->header ? 0.0 : 20.0);
    double below = 4.0 * (radio->spreading - (radio->slow ? 2.0 : 0.0));
    double symbols = 8.0 + fmax(ceil(top / below) * radio->coding, 0.0);

    return air_symbol_us(radio) * (radio->preamble + 4.25 + symbols);
}

/*****************************************************************************************************/
/**
 * @brief The supply of a chip comes on.
 *
 * @param[in,out] chip  The chip. What a test made of it stays.
 */
void chip_power_on(chip_t *chip)
{
    chip_t old = *chip;

    chip_mode(chip, CHIP_STANDBY);
    memset(chip, 0, sizeof(*chip));
    chip->node     = old.node;
    chip->commands = old.commands;
    chip->resets   = old.resets;
    chip->needs_mv = old.needs_mv;
    chip->version  = old.version;
    chip->dead     = old.dead;
    chip->deaf     = old.deaf;
    chip->noisy    = old.noisy;
    chip->hears    = old.hears;
    chip->checks   = old.checks;
    chip->spi_good = old.spi_good;
    chip->spi_bad  = old.spi_bad;
    chip->mode     = CHIP_STANDBY;
    chip->since    = air_now;
    chip->locked   = -1;
    chip_family_power_on(chip);
}

/*****************************************************************************************************/
/**
 * @brief CS goes low or high.
 *
 * @param[in,out] chip      The chip.
 * @param[in]     selected  true: low.
 */
void chip_select(chip_t *chip, bool selected)
{
    if (selected && !chip->selected)
    {
        if ((chip->dead == CHIP_ALIVE) && (air_now < chip->busy))
        {
            chip_wrong("talks to a chip that is busy", 0U);
        }

        chip->spi_count = 0U;
        chip->spoiled   = false;
    }

    if (!selected && chip->selected && (chip->dead == CHIP_ALIVE) && !chip->spoiled &&
        (chip->spi_count != 0U))
    {
        chip->commands++;
        chip_command(chip);
    }

    chip->selected = selected;
}

/*****************************************************************************************************/
/**
 * @brief Change what the chip does.
 *
 * @param[in,out] chip  The chip.
 * @param[in]     mode  What from now on.
 */
void chip_mode(chip_t *chip, chip_mode_t mode)
{
    /* What it was sending ends in the middle. */
    for (uint32_t i = (air_count > 40U) ? (air_count - 40U) : 0U; i < air_count; i++)
    {
        air_packets[i].cut = air_packets[i].cut || ((air_packets[i].from == chip->node) &&
                                                    (chip->mode == CHIP_SEND) &&
                                                    (air_packets[i].end > air_now));
    }

    chip->mode   = mode;
    chip->since  = air_now;
    chip->locked = -1;
    chip->preamble = 0U;
}

/*****************************************************************************************************/
/**
 * @brief It begins to look whether somebody sends.
 *
 * @param[in,out] chip     The chip.
 * @param[in]     symbols  How long.
 */
void chip_check(chip_t *chip, uint8_t symbols)
{
    chip_mode(chip, CHIP_CHECK);
    chip->until = air_now + (uint64_t)(air_symbol_us(&chip->radio) * (symbols + 0.5)) + 100U;
    chip->checks++;
}

/*****************************************************************************************************/
/**
 * @brief It begins to send.
 *
 * @param[in,out] chip  The chip.
 * @param[in]     at    Where in its buffer.
 * @param[in]     len   How many bytes.
 */
void chip_send(chip_t *chip, uint8_t at, uint8_t len)
{
    uint8_t data[256];

    for (uint32_t i = 0U; i < len; i++)
    {
        data[i] = chip->buffer[(at + i) & 0xFFU];
    }

    if (len == 0U)
    {
        chip_wrong("sends nothing", 0U);
    }

    chip_mode(chip, CHIP_SEND);
    chip->until = air_send(chip->node, data, len);
}

/*****************************************************************************************************/
/**
 * @brief A random number of its noise.
 *
 * @return It.
 */
uint8_t chip_noise(void)
{
    air_random = (air_random * 1103515245U) + 12345U;

    return (uint8_t)(air_random >> 16);
}

/*****************************************************************************************************/
/**
 * @brief Fail the test, with what the library did wrong.
 *
 * @param[in] what   What.
 * @param[in] value  A number that belongs to it.
 */
void chip_wrong(const char *what, uint32_t value)
{
    char text[120];

    (void)snprintf(text, sizeof(text), "The library %s (0x%lX)", what, (unsigned long)value);
    TEST_FAIL_MESSAGE(text);
}

/*****************************************************************************************************/
/**
 * @brief The library gives the antenna another place. The tests write that down.
 *
 * @param[in] antenna  Where.
 */
void lora_antenna_cb(lora_antenna_t antenna)
{
    air_nodes[air_node].antenna = antenna;
}

/*****************************************************************************************************/
/**
 * @brief Where a failed assert_param lands.
 *
 * @param[in] file  The file.
 * @param[in] line  The line.
 */
void assert_failed(uint8_t *file, uint32_t line)
{
    UNITY_TEST_FAIL(line, (const char *)file);
}

/*****************************************************************************************************/
/**
 * @brief The ms since start up. Every node has a clock of its own, near its end.
 *
 * @return The time.
 */
uint32_t HAL_GetTick(void)
{
    return (uint32_t)(air_now / 1000U) + air_nodes[air_node].ticks;
}

/*****************************************************************************************************/
/**
 * @brief Drive pins high or low.
 *
 * @param[in] GPIOx     The port.
 * @param[in] GPIO_Pin  The pin.
 * @param[in] PinState  The level.
 */
void HAL_GPIO_WritePin(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin, GPIO_PinState PinState)
{
    chip_t *chip = air_chip();
    bool low = (PinState == GPIO_PIN_RESET);

    air_update();

    if ((GPIOx == LORA_CS_GPIO_Port) && (GPIO_Pin == LORA_CS_Pin))
    {
        chip_select(chip, low);
    }
#if defined(LORA_RESET_PORT)
    else if ((GPIOx == LORA_RESET_GPIO_Port) && (GPIO_Pin == LORA_RESET_Pin))
    {
        if (chip->reset && !low)
        {
            if ((air_now - chip->since) < 100U)
            {
                chip_wrong("lets go of RESET too soon", 0U);
            }

            chip_power_on(chip);
            chip->resets++;
#if (LORA_CHIP == LORA_CHIP_SX127X)
            /* It has no pin that says so, but it needs this time. */
            chip->busy = air_now + 5000U;
#endif
        }
        else if (low)
        {
            chip_mode(chip, CHIP_STANDBY);
        }
        else
        {
            /* It was high already. */
        }

        chip->reset = low;
    }
#endif
    else
    {
        chip_wrong("drives a pin that is not its own", GPIO_Pin);
    }
}

/*****************************************************************************************************/
/**
 * @brief The level of a pin. Each question takes some time, as it does for a real CPU.
 *
 * @param[in] GPIOx     The port.
 * @param[in] GPIO_Pin  The pin.
 * @return The level.
 */
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin)
{
    const chip_t *chip = air_chip();
    bool high = false;

    if ((GPIOx != LORA_BUSY_GPIO_Port) || (GPIO_Pin != LORA_BUSY_Pin))
    {
        chip_wrong("reads a pin that is not its own", GPIO_Pin);
    }

    air_depth++;
    air_move(5U);
    air_depth--;

    high = (chip->dead == CHIP_DEAD) ||
           ((chip->dead == CHIP_ALIVE) && (chip->reset || (air_now < chip->busy)));

    return high ? GPIO_PIN_SET : GPIO_PIN_RESET;
}

/*****************************************************************************************************/
/**
 * @brief Send Size bytes.
 *
 * @param[in] hspi     The SPI.
 * @param[in] pData    The bytes.
 * @param[in] Size     How many.
 * @param[in] Timeout  The longest wait. Not used.
 * @return HAL_OK, or HAL_ERROR if the test says so.
 */
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *hspi, uint8_t *pData, uint16_t Size,
                                   uint32_t Timeout)
{
    uint8_t nothing[300];

    TEST_ASSERT_LESS_OR_EQUAL_UINT16(sizeof(nothing), Size);

    return HAL_SPI_TransmitReceive(hspi, pData, nothing, Size, Timeout);
}

/*****************************************************************************************************/
/**
 * @brief Send and receive Size bytes at once.
 *
 * @param[in]  hspi     The SPI.
 * @param[in]  pTxData  The bytes to send.
 * @param[out] pRxData  Where those that come in go.
 * @param[in]  Size     How many.
 * @param[in]  Timeout  The longest wait. Not used.
 * @return HAL_OK, or HAL_ERROR if the test says so.
 */
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *hspi, uint8_t *pTxData,
                                          uint8_t *pRxData, uint16_t Size, uint32_t Timeout)
{
    chip_t *chip = air_chip();
    HAL_StatusTypeDef status = HAL_OK;

    TEST_ASSERT_EQUAL_PTR(&LORA_SPI, hspi);
    TEST_ASSERT_NOT_EQUAL_MESSAGE(0U, Size, "The HAL refuses a transfer of 0 bytes");
    TEST_ASSERT_NOT_EQUAL_MESSAGE(0U, Timeout, "no time for the transfer");

    if (!chip->selected)
    {
        chip_wrong("talks to a chip it did not select", 0U);
    }

    if ((chip->spi_good == 0U) && (chip->spi_bad != 0U))
    {
        chip->spi_bad--;
        chip->spoiled = true;
        status = HAL_ERROR;
    }
    else
    {
        chip->spi_good -= (chip->spi_good != 0U) ? 1U : 0U;

        for (uint16_t i = 0U; i < Size; i++)
        {
            uint8_t in = pTxData[i];

            pRxData[i] = (chip->dead == CHIP_ALIVE) ? chip_byte(chip, in)
                                                     : ((chip->dead != CHIP_DEAD_LOW) ? 0xFFU : 0U);

            if (chip->spi_count < sizeof(chip->spi_in))
            {
                chip->spi_in[chip->spi_count] = in;
                chip->spi_count++;
            }
        }

        /* 8 MHz. */
        air_depth++;
        air_move(Size);
        air_depth--;
    }

    return status;
}

/*****************************************************************************************************/
/**
 * @brief Pause a wait. The other nodes go on meanwhile.
 */
void osal_pause(void)
{
    air_pauses++;
    air_move(air_pause_us);

    /* A real one waits for the mutex. It has none of its own that pauses in turn, and does not
       run while another node has the library. */
    if ((air_thread != NULL) && !air_inside && (air_depth == 0U) && (lora.priv.mutex.unused == 0U))
    {
        air_inside = true;
        air_thread();
        air_inside = false;
    }
}

/*****************************************************************************************************/
/**
 * @brief Wait at least ms milliseconds.
 *
 * @param[in] ms  How long.
 */
void osal_delay_ms(uint32_t ms)
{
    air_move((uint64_t)ms * 1000U);
}

/*****************************************************************************************************/
/**
 * @brief Create a mutex, unless the test says it cannot be made.
 *
 * @param[in] mutex  Which one.
 * @return What the test chose.
 */
osal_err_t osal_mutex_create(osal_mutex_t *mutex)
{
    mutex->unused = 0U;

    return air_create_err;
}

/*****************************************************************************************************/
/**
 * @brief Take a mutex, answering as the test chose. Taking one twice would hang a thread for ever.
 *
 * @param[in] mutex       Which one.
 * @param[in] timeout_ms  The longest wait.
 * @return What the test chose, or OSAL_ERR_TIMEOUT if it is taken and there is no wait.
 */
osal_err_t osal_mutex_lock(osal_mutex_t *mutex, uint32_t timeout_ms)
{
    osal_err_t err = OSAL_ERR_NONE;

    if ((air_lock_err != OSAL_ERR_NONE) && (air_lock_after == 0U))
    {
        err = air_lock_err;
    }
    else if (mutex->unused != 0U)
    {
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, timeout_ms, "the mutex is taken, this waits for ever");
        err = OSAL_ERR_TIMEOUT;
    }
    else
    {
        air_lock_after -= (air_lock_after != 0U) ? 1U : 0U;
        mutex->unused = 1U;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Give a mutex back.
 *
 * @param[in] mutex  Which one.
 */
void osal_mutex_unlock(osal_mutex_t *mutex)
{
    TEST_ASSERT_EQUAL_MESSAGE(1U, mutex->unused, "gives back a mutex it does not have");
    mutex->unused = 0U;
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Let time go on, and the nodes that have an app run.
 *
 * @param[in] us  How long.
 */
static void air_move(uint64_t us)
{
    uint64_t end = air_now + us;
    uint64_t next = 0U;

    while (air_now < end)
    {
        /* Never more than to the next millisecond, when the apps run. */
        next = ((air_now / 1000U) + 1U) * 1000U;
        air_now = (next < end) ? next : end;
        air_update();

        if ((air_depth == 0U) && (air_now == next))
        {
            air_apps();
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Do what the chips and the air did until now.
 */
static void air_update(void)
{
    while ((air_first < air_count) && air_packets[air_first].over)
    {
        air_first++;
    }

    for (uint32_t i = air_first; i < air_count; i++)
    {
        if (!air_packets[i].begun)
        {
            air_preamble(i);
        }

        if (!air_packets[i].begun && (air_now >= air_packets[i].header))
        {
            air_packets[i].begun = true;
            air_header(i);
        }

        if (!air_packets[i].over && (air_now >= air_packets[i].end))
        {
            air_packets[i].over = true;
            air_over(i);
        }
    }

    for (uint8_t i = 0U; i < AIR_NODES; i++)
    {
        chip_t *chip = &air_nodes[i].chip;

        if ((chip->dead != CHIP_ALIVE) || chip->deaf || (air_now < chip->until))
        {
            /* Nothing yet, or never. */
        }
        else if (chip->mode == CHIP_SEND)
        {
            chip->events |= CHIP_SENT;
            chip_mode(chip, CHIP_STANDBY);
        }
        else if (chip->mode == CHIP_CHECK)
        {
            chip->events |= CHIP_CHECKED;

            if (chip->noisy || air_is_taken(i, chip->since, chip->until))
            {
                chip->events |= CHIP_TAKEN;
            }

            chip_mode(chip, CHIP_STANDBY);
        }
        else
        {
            /* It listens or waits. */
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Those who listen to a preamble for five symbols know that there is one.
 *
 * @param[in] index  The packet.
 */
static void air_preamble(uint32_t index)
{
    const air_packet_t *packet = &air_packets[index];
    double symbol = air_symbol_us(&packet->radio);
    uint64_t over = packet->start + (uint64_t)(symbol * (packet->radio.preamble + 4.25));

    for (uint8_t i = 0U; i < AIR_NODES; i++)
    {
        chip_t *chip = &air_nodes[i].chip;
        uint64_t heard = ((chip->since > packet->start) ? chip->since : packet->start) +
                         (uint64_t)(symbol * 5.0);

        if ((chip->dead == CHIP_ALIVE) && (chip->mode == CHIP_RECEIVE) && (chip->preamble == 0U) &&
            (heard <= over) && (air_now >= heard) && (air_rssi[packet->from][i] != 0) &&
            air_fits(&packet->radio, &chip->radio))
        {
            chip->preamble = index + 1U;
            chip->events  |= CHIP_PREAMBLE;
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief The header of a packet is over: those who listen know now that one comes.
 *
 * @param[in] index  The packet.
 */
static void air_header(uint32_t index)
{
    const air_packet_t *packet = &air_packets[index];
    uint64_t late = packet->start + (uint64_t)(air_symbol_us(&packet->radio) *
                                               (packet->radio.preamble + 4.25 - 6.0));

    for (uint8_t i = 0U; i < AIR_NODES; i++)
    {
        chip_t *chip = &air_nodes[i].chip;

        /* It needs six symbols of the preamble. */
        if ((chip->dead == CHIP_ALIVE) && (chip->mode == CHIP_RECEIVE) && (chip->since <= late) &&
            (chip->locked < 0) && (air_rssi[packet->from][i] != 0) &&
            air_fits(&packet->radio, &chip->radio) &&
            ((air_gets == NULL) || air_gets(packet, i)))
        {
            chip->locked = (int32_t)index;
            chip->events |= CHIP_HEADER;
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief A packet is over: those who heard its header have it now.
 *
 * @param[in] index  The packet.
 */
static void air_over(uint32_t index)
{
    const air_packet_t *packet = &air_packets[index];

    for (uint8_t i = 0U; i < AIR_NODES; i++)
    {
        chip_t *chip = &air_nodes[i].chip;

        if ((chip->dead == CHIP_ALIVE) && (chip->locked == (int32_t)index))
        {
            chip->locked   = -1;
            chip->preamble = 0U;
            chip->rx_len  = packet->len;
            chip->rx_at   = chip->rx_next;
            chip->rx_next = (uint8_t)(chip->rx_next + packet->len);
            chip->rx_rssi = air_rssi[packet->from][i];
            chip->rx_snr  = (chip->rx_rssi > -110) ? 9 : (int8_t)(chip->rx_rssi + 110);

            for (uint32_t j = 0U; j < packet->len; j++)
            {
                chip->buffer[(chip->rx_at + j) & 0xFFU] = packet->data[j];
            }

            chip->events |= CHIP_RECEIVED;
            chip->events |= (packet->cut || air_disturbed(index, i)) ? CHIP_BROKEN : 0U;
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Can a radio that is set like this hear one that is set like that?
 *
 * @param[in] a  The one that sends.
 * @param[in] b  The one that listens.
 * @return true if so.
 */
static bool air_fits(const chip_radio_t *a, const chip_radio_t *b)
{
    /* The chips count in steps, so two of them are never on the same frequency to the Hz. */
    uint32_t apart = (a->hz > b->hz) ? (a->hz - b->hz) : (b->hz - a->hz);

    return (apart < 1000U) && (a->bandwidth == b->bandwidth) && (a->spreading == b->spreading) &&
           (a->slow == b->slow) && (a->sync_word == b->sync_word) && (a->inverted == b->inverted) &&
           a->header && b->header;
}

/*****************************************************************************************************/
/**
 * @brief Was somebody else on the air as well?
 *
 * @param[in] index  The packet.
 * @param[in] node   The node that heard it.
 * @return true if so, and not much weaker.
 */
static bool air_disturbed(uint32_t index, uint8_t node)
{
    const air_packet_t *packet = &air_packets[index];
    bool disturbed = false;

    for (uint32_t i = (air_count > 40U) ? (air_count - 40U) : 0U; i < air_count; i++)
    {
        const air_packet_t *other = &air_packets[i];
        int16_t strong = air_rssi[other->from][node];

        disturbed = disturbed || ((i != index) && (strong != 0) && (other->start < packet->end) &&
                                  (other->end > packet->start) &&
                                  (strong > (air_rssi[packet->from][node] - 10)) &&
                                  air_fits(&other->radio, &packet->radio));
    }

    return disturbed;
}

/*****************************************************************************************************/
/**
 * @brief Let the other nodes do what they do.
 */
static void air_apps(void)
{
    uint8_t node = air_node;

    air_depth++;

    for (uint8_t i = 0U; i < AIR_NODES; i++)
    {
        if ((i != node) && (air_nodes[i].app != NULL) && (air_now >= air_nodes[i].next))
        {
            air_nodes[i].next = air_now + ((uint64_t)air_nodes[i].every_ms * 1000U);
            air_on(i);
            air_nodes[i].app();
        }
    }

    air_on(node);
    air_depth--;
}

/*****************************************************************************************************/
/**
 * @brief The chip of the node that runs.
 *
 * @return It.
 */
static chip_t* air_chip(void)
{
    TEST_ASSERT_NOT_EQUAL_MESSAGE(AIR_NOBODY, air_node, "no node runs");

    return &air_nodes[air_node].chip;
}
