/**
 * @file        lora_bus.c
 * @brief       The SPI and the pins of the radio.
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

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* A transfer, in milliseconds. 255 bytes take 2 ms at 1 MHz. */
#define LORA_SPI_MS             100U

/* A chip with a BUSY pin after its reset. An LR11xx loads its firmware for 0.3 seconds. */
#define LORA_RESET_MS           1000U

/* Any command. The longest is a calibration, with a TCXO that has to start first. */
#define LORA_READY_MS           100U

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static void lora_bus_begin(const uint8_t *head, uint8_t head_len);
static void lora_bus_end(HAL_StatusTypeDef status);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Give the chip a reset, and wait until it is up. Without a pin for it, nothing happens.
 */
void lora_bus_reset(void)
{
#ifdef LORA_RESET_PORT
    HAL_GPIO_WritePin(LORA_RESET_PORT, LORA_RESET_PIN, GPIO_PIN_RESET);
    osal_delay_ms(2U);
    HAL_GPIO_WritePin(LORA_RESET_PORT, LORA_RESET_PIN, GPIO_PIN_SET);
    osal_delay_ms(10U);
#endif

    lora_bus_ready(LORA_RESET_MS);
}

/*****************************************************************************************************/
/**
 * @brief Wait until the chip takes a command. An SX127x has no pin for that and always does.
 *
 * @param[in] timeout_ms  The longest wait. After it the chip counts as gone.
 */
void lora_bus_ready(uint32_t timeout_ms)
{
#if (LORA_CHIP != LORA_CHIP_SX127X)
    uint32_t start = HAL_GetTick();
    uint32_t waited = 0U;

    while ((lora.priv.bus_err == LORA_ERR_NONE) &&
           (HAL_GPIO_ReadPin(LORA_BUSY_PORT, LORA_BUSY_PIN) != GPIO_PIN_RESET))
    {
        waited = HAL_GetTick() - start;

        if (waited > timeout_ms)
        {
            lora.priv.bus_err = LORA_ERR_NO_DEVICE;
        }
        else if (waited > 1U)
        {
            /* Most commands take microseconds, too short for other threads to run in between. */
            osal_pause();
        }
        else
        {
            /* Ask again at once. */
        }
    }
#else
    (void)timeout_ms;
#endif
}

/*****************************************************************************************************/
/**
 * @brief Send a command and what belongs to it.
 *
 * @param[in] head      The command.
 * @param[in] head_len  Its bytes.
 * @param[in] data      What belongs to it.
 * @param[in] len       Its bytes, or 0.
 */
void lora_bus_send(const uint8_t *head, uint8_t head_len, const uint8_t *data, uint8_t len)
{
    HAL_StatusTypeDef status = HAL_OK;

    lora_bus_ready(LORA_READY_MS);

    /* After something went wrong all else is left out, so the caller asks once, at the end. */
    if (lora.priv.bus_err == LORA_ERR_NONE)
    {
        lora_bus_begin(head, head_len);

        if ((lora.priv.bus_err == LORA_ERR_NONE) && (len != 0U))
        {
            status = HAL_SPI_Transmit(lora.priv.hspi, (uint8_t *)data, len, LORA_SPI_MS);
        }

        lora_bus_end(status);
    }
}

/*****************************************************************************************************/
/**
 * @brief Send a command and take the answer, in the same transfer.
 *
 * @param[in]  head      The command, with the bytes to skip after it.
 * @param[in]  head_len  Its bytes, or 0 for an answer that needs no command.
 * @param[out] data      The answer. All 0 if it cannot be had.
 * @param[in]  len       Its bytes, or 0.
 */
void lora_bus_get(const uint8_t *head, uint8_t head_len, uint8_t *data, uint8_t len)
{
    HAL_StatusTypeDef status = HAL_OK;

    /* What goes out meanwhile must be 0: an LR11xx would take anything else for a command. */
    memset(data, 0, len);
    lora_bus_ready(LORA_READY_MS);

    if (lora.priv.bus_err == LORA_ERR_NONE)
    {
        lora_bus_begin(head, head_len);

        if ((lora.priv.bus_err == LORA_ERR_NONE) && (len != 0U))
        {
            status = HAL_SPI_TransmitReceive(lora.priv.hspi, data, data, len, LORA_SPI_MS);
        }

        lora_bus_end(status);
    }
}

/*****************************************************************************************************/
/**
 * @brief The first thing that went wrong since the last call, and forget it.
 *
 * @return LORA_ERR_NONE, LORA_ERR_SPI, or LORA_ERR_NO_DEVICE for a BUSY pin that stays high.
 */
lora_err_t lora_bus_result(void)
{
    lora_err_t err = lora.priv.bus_err;

    lora.priv.bus_err = LORA_ERR_NONE;

    return err;
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Select the chip and send it a command.
 *
 * @param[in] head      The command.
 * @param[in] head_len  Its bytes, or 0.
 */
static void lora_bus_begin(const uint8_t *head, uint8_t head_len)
{
    HAL_GPIO_WritePin(LORA_CS_PORT, LORA_CS_PIN, GPIO_PIN_RESET);

    if ((head_len != 0U) &&
        (HAL_SPI_Transmit(lora.priv.hspi, (uint8_t *)head, head_len, LORA_SPI_MS) != HAL_OK))
    {
        lora.priv.bus_err = LORA_ERR_SPI;
    }
}

/*****************************************************************************************************/
/**
 * @brief Let go of the chip, which then does what it was told.
 *
 * @param[in] status  How the rest of the transfer went.
 */
static void lora_bus_end(HAL_StatusTypeDef status)
{
    HAL_GPIO_WritePin(LORA_CS_PORT, LORA_CS_PIN, GPIO_PIN_SET);

    if (status != HAL_OK)
    {
        lora.priv.bus_err = LORA_ERR_SPI;
    }
}
