# Amplifier Power Controller

HSS firmware for a general-purpose amplifier power control module. The first board profile targets the STM32C011J6Mx on the subwoofer PCB. The controller monitors the H11AA1 zero-cross signal, sequences the TDA7294 mute and standby controls, and wakes on audio at PA12. The board powers the amplifier rails directly. Firmware uses a settling delay after AC qualification.

| Signal | MCU | Behavior |
| --- | --- | --- |
| AC_SENSE | PB7, pad 1 | Rising-edge EXTI. Four consecutive 7–12 ms intervals qualify AC. Loss of lock or a 25 ms pulse timeout triggers shutdown. |
| STANDBY | PA8, pad 5 | Low asserts standby at the logic interface. |
| SIGNAL_SENCE | PA12, pad 6 | ADC1_IN12, 12-bit samples at 2 kHz via TIM3 and circular DMA. |
| MUTE | PA14, pad 8 | Low asserts mute at the logic interface. Shares the SWCLK pad. |

## Build

Firmware requires CMake 3.20+, Ninja, Python 3 and the ARM GNU toolchain. CMake fetches HSS `v0.8.0`, which supplies the STM32C0 reference startup, CMSIS and HAL baseline. CMake stages an application board in the build tree with the project's EXTI and watchdog roles and the additional STM32CubeC0 ADC/IWDG modules. The app owns the peripheral setup in `src/board_io.c` and `src/audio_adc.c`.

```sh
cmake -S . -B build/firmware -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc-toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Debug
cmake --build build/firmware
```

For offline builds, add `-DFETCHCONTENT_SOURCE_DIR_HSS_FRAMEWORK=/path/to/stm32-baremetal-framework` pointing to an HSS v0.8.0 checkout. Build outputs include `amplifier_power_controller.elf`, `.hex`, `.bin`, and `.map`.

```sh
cmake -S . -B build/host -G Ninja
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

## Bring-up

The firmware assumes a working PA12 conditioning circuit and a verified 3.3 V logic-side interface for MUTE and STANDBY. Check the existing 5 V feedback path and the reset levels before powering the amplifier with this image. The app switches PA14 to GPIO after startup. Use SWD connect-under-reset for recovery and verify the shared signal with the amplifier disabled.

The initial values in `src/settings.h` are 500 ms rail settling, 100 ms standby-release delay, 20 ms mute-to-standby guard, 30 seconds to mute on silence and five minutes to standby. The ADC detector compares peak-to-peak samples over 50 ms windows, with 48-count wake and 24-count release thresholds. It requires two qualifying windows to wake. Check idle noise, low-level input and clipping after adding the analog front end. Stale or invalid ADC data mutes the amplifier and sends it to standby after the guard interval. The watchdog is nominally 500 ms. Read `amplifier_reset_flags` in a debugger for the saved RCC reset flags, including `RCC_CSR2_IWDGRSTF`.

See the [architecture and bench matrix](docs/superpowers/plans/2026-12-21-amplifier-power-controller.md).
