/**
 * @file        tests.h
 * @brief       The groups of tests, and what they share.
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

#ifndef TESTS_H
#define TESTS_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include "fake_air.h"
#include "unity.h"
#include <string.h>

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/** The numbers of the nodes: air_begin() gives node 0 the number 10, and so on. */
#define NODE(place)             ((uint8_t)(10U + (place)))

/** The chip works at 2.4 GHz. */
#define HIGH_BAND               (LORA_FREQUENCY > 1000000000U)

/** The most a test waits for anything, in ms. A message with all its tries is through by then. */
#define LONG_MS                 200000U

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief The chip is set up and used as its datasheet says.
 */
void test_chip(void);

/*****************************************************************************************************/
/**
 * @brief When a node sends.
 */
void test_air(void);

/*****************************************************************************************************/
/**
 * @brief The network: answers, tries, relays.
 */
void test_net(void);

/*****************************************************************************************************/
/**
 * @brief The key.
 */
void test_key(void);

/*****************************************************************************************************/
/**
 * @brief Without the network.
 */
void test_raw(void);

/*****************************************************************************************************/
/**
 * @brief What goes wrong, and how it goes on after that.
 */
void test_fault(void);

#endif /* TESTS_H */
