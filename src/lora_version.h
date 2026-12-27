/**
 * @file        lora_version.h
 * @brief       The version of lora, written by libNIMA from libnima.yml.
 *
 * Change version: in libnima.yml, not this file. libNIMA writes it again on every
 * install, and its editor whenever it saves libnima.yml.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef LORA_VERSION_H
#define LORA_VERSION_H

#define LORA_VERSION_MAJOR      2
#define LORA_VERSION_MINOR      0
#define LORA_VERSION_PATCH      0

/** The version as one number, for #if LORA_VERSION >= LORA_VERSION_OF(1, 2, 0). */
#define LORA_VERSION_OF(major, minor, patch)  ((major) * 65536UL + (minor) * 256UL + (patch))
#define LORA_VERSION            LORA_VERSION_OF(LORA_VERSION_MAJOR, LORA_VERSION_MINOR, LORA_VERSION_PATCH)

/** The version as text, such as "1.2.0", made from the three numbers. */
#define LORA_VERSION_STRING     LORA_VERSION_TEXT(LORA_VERSION_MAJOR) "." \
                                LORA_VERSION_TEXT(LORA_VERSION_MINOR) "." \
                                LORA_VERSION_TEXT(LORA_VERSION_PATCH)
#define LORA_VERSION_TEXT(x)    LORA_VERSION_TEXT_(x)
#define LORA_VERSION_TEXT_(x)   #x

#endif /* LORA_VERSION_H */
