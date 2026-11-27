#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/host
cc_host=${CC:-gcc}
flags=(-std=c11 -O1 -g -Wall -Wextra -Werror -Wno-int-to-pointer-cast
  -DUSE_HAL_DRIVER -DSTM32F103xB -DHOST_TEST
  -ICore/Inc -IDrivers/STM32F1xx_HAL_Driver/Inc
  -IDrivers/STM32F1xx_HAL_Driver/Inc/Legacy
  -IDrivers/CMSIS/Device/ST/STM32F1xx/Include -IDrivers/CMSIS/Include
  -Itests -include tests/host_mmio.h)
if [[ "$(uname -s)" == Linux && "${HOST_SANITIZERS:-1}" != 0 ]]; then
  flags+=(-fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all)
fi
sources=(tests/host_mmio.c tests/test_firmware.c
  Core/Src/app.c Core/Src/app_fsm.c Core/Src/inputs.c Core/Src/outputs.c
  Core/Src/presence.c Core/Src/seat_thermal.c Core/Src/temperature.c
  Core/Src/scheduler.c Core/Src/log_uart.c)
"$cc_host" "${flags[@]}" "${sources[@]}" -lm -o build/host/test_firmware
"$cc_host" "${flags[@]}" tests/host_mmio.c tests/test_pinmap.c -o build/host/test_pinmap
"$cc_host" "${flags[@]}" tests/host_mmio.c tests/test_drivers.c Core/Src/dht11.c Core/Src/ds18b20.c -o build/host/test_drivers
build/host/test_firmware
build/host/test_pinmap
build/host/test_drivers
