/**
 * @file        test_main.c
 * @brief       Runs all tests of lora, on nodes with fake chips.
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
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Unity calls it before each test.
 */
void setUp(void)
{
    air_start();
}

/*****************************************************************************************************/
/**
 * @brief Unity calls it after each test. No node may keep a mutex, or leave its chip selected.
 */
void tearDown(void)
{
    air_on(AIR_NOBODY);

    for (uint8_t i = 0U; i < AIR_NODES; i++)
    {
        TEST_ASSERT_EQUAL_MESSAGE(0U, air_nodes[i].lora.priv.mutex.unused, "keeps the mutex");
        TEST_ASSERT_EQUAL_MESSAGE(0U, air_nodes[i].lora.priv.sender.unused, "keeps the sender");
        TEST_ASSERT_FALSE_MESSAGE(air_nodes[i].chip.selected, "leaves the chip selected");
    }
}

/*****************************************************************************************************/
/**
 * @brief Run them.
 *
 * @return 0 if all went well.
 */
int main(void)
{
    UNITY_BEGIN();
    test_chip();
    test_air();
    test_net();
    test_key();
    test_raw();
    test_fault();

    return UNITY_END();
}
