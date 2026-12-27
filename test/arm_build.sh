#!/bin/sh
# Compiles every source once with arm-none-eabi-gcc, for the settings given in the
# environment. CI calls it for each core, RTOS, chip, and with and without the network
# and the key.
#
#   CPU=cortex-m4 RTOS=NONE CHIP=SX126X NETWORK=1 KEY=1 sh test/arm_build.sh
#
# osal is taken from OSAL, by default the folder osal at the top of this repository,
# where CI puts it.
set -e

root=$(cd "$(dirname "$0")/.." && pwd)
osal=$(cd "${OSAL:-$root/osal}" && pwd)

frequency=434000000U
if [ "${CHIP:-SX127X}" = SX128X ]; then
    frequency=2450000000U
fi

out=$(mktemp -d)
trap 'cd "$root" && rm -rf "$out"' EXIT

cd "$out"
arm-none-eabi-gcc -c "$root"/src/*.c \
    -mthumb -mcpu="${CPU:-cortex-m4}" -std=c11 "${OPT:--Os}" \
    -Wall -Wextra -Wpedantic -Werror -Wundef \
    -I"$root/test/stub" -I"$osal/src" -I"$osal/test/stub" \
    -DOSAL_CONFIG_H -DOSAL_RTOS=OSAL_RTOS_"${RTOS:-NONE}" \
    -DLORA_CONFIG_H -DLORA_CHIP=LORA_CHIP_"${CHIP:-SX127X}" -DLORA_PA=LORA_PA_"${PA:-HIGH}" \
    -DLORA_SPI=hspi1 \
    -DLORA_CS_PORT=LORA_CS_GPIO_Port -DLORA_CS_PIN=LORA_CS_Pin \
    -DLORA_RESET_PORT=LORA_RESET_GPIO_Port -DLORA_RESET_PIN=LORA_RESET_Pin \
    -DLORA_BUSY_PORT=LORA_BUSY_GPIO_Port -DLORA_BUSY_PIN=LORA_BUSY_Pin \
    -DLORA_TCXO_MV="${TCXO:-0}" -DLORA_DCDC=1 -DLORA_DIO2_SWITCH=1 \
    -DLORA_LR11XX_SWITCH="0x0FU, 0x00U, 0x01U, 0x03U, 0x02U, 0x00U" \
    -DLORA_FREQUENCY=$frequency -DLORA_POWER=10 -DLORA_RANGE=LORA_RANGE_NORMAL \
    -DLORA_USE_NETWORK="${NETWORK:-1}" -DLORA_NETWORK=1U -DLORA_TRIES=4U \
    -DLORA_HOPS="${HOPS:-0U}" -DLORA_LOOP_MS=20U -DLORA_USE_KEY="${KEY:-0}" \
    -DLORA_DATA_MAX=64U -DLORA_INBOX=4U -DLORA_OUTBOX=4U -DLORA_PEERS=8U

if [ -n "$SIZE" ]; then
    arm-none-eabi-size -t ./*.o
fi
