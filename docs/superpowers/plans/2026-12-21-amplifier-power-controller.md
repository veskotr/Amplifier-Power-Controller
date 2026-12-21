# Amplifier Power Controller Implementation Plan

**Goal** — Build an HSS firmware project for the subwoofer PCB that qualifies AC, sequences the TDA7294, enters standby during silence, and recovers from firmware hangs.

**Architecture** — A nonblocking C11 superloop runs a host-testable state machine. HSS and CubeMX provide the board startup, GPIO, EXTI and watchdog. The application owns the sequencing policy, AC qualification and ADC signal detector.

## Board findings and bring-up constraints

The design is in `../pcb-designs/boards/sub-woofer-pcb`. The schematic and PCB were inspected at PCB repository revision `415e427`. The controller is U5, an STM32C011J6Mx in SO8N.

| Board net | MCU pad | Proposed function |
| --- | --- | --- |
| AC_SENSE | 1 | PB7 EXTI, rising edge initially |
| STANDBY | 5 | PA8 GPIO after electrical review |
| SIGNAL_SENCE | 6 | PA12 / ADC1_IN12, with analog front end still to add |
| MUTE | 8 | Shares SWCLK/PA14 on the PCB and needs a board decision |
| NRST / SWDIO | 4 / 7 | Preserve reset and SWD access |

The H11AA1 senses one transformer-secondary leg relative to center tap. Its collector has a 10 kΩ pull-up to 3.3 V, so it is expected to pulse high around each crossing and stay high with AC absent. Expect one chosen edge per half-cycle, roughly every 10 ms at 50 Hz or 8.33 ms at 60 Hz. Measure pulse width and edge timing across supply conditions before locking the filter. AC pulses qualify the source. The MCU has no rail switch or rail-ready feedback, so startup uses a measured settling delay.

**Review MUTE and STANDBY before driving either net on the populated board.** Both nets connect the MCU to the corresponding TDA7294 pin and to a 5 V transistor circuit that feeds back onto the same net. The TDA7294 specifies a 3.5 V minimum release threshold for mute and standby, above the MCU's 3.3 V supply. Trace assertion, release, reset, and unpowered conditions. Verify MCU pin voltage and current limits, discharge timing, and default mute/standby behavior. Prefer separate 3.3 V logic-side and amplifier-side nodes with defined safe reset levels, and preserve a usable SWCLK path. Scope board-side levels during SWD attach, MCU reset and brownout with the amplifier disabled. [TDA7294 datasheet, electrical characteristics and Figure 18](https://www.st.com/resource/en/datasheet/tda7294.pdf) · [STM32C011 datasheet, SO8N pinout and electrical limits](https://www.st.com/resource/en/datasheet/stm32c011j6.pdf)

The PA12 net exists but the audio conditioning circuit is absent. Use the buffered, pre-volume `RAW_AUDIO` node as the initial tap candidate. Verify that it represents every intended input route. Add a high-impedance, AC-coupled, biased and bandwidth-limited front end with input protection sized for the actual signal and MCU power-off conditions. Keep the preamp and ADC available in amplifier standby so audio can wake the unit. Validate that behavior on the board.

## Control policy

```mermaid
stateDiagram-v2
    [*] --> WaitAC
    WaitAC --> Standby: qualified AC and rail settle
    Standby --> Waking: qualified audio or fixed-on bench mode
    Waking --> Playing: standby release delay elapsed
    Waking --> Muted: audio no longer qualifies
    Playing --> Muted: silence timeout
    Muted --> Playing: audio returns after minimum mute interval
    Muted --> Standby: standby timeout
```

- **Boot and reset.** Hardware defaults to mute asserted and standby asserted. Firmware preloads the safe output levels before enabling GPIO output. Keep both asserted until qualified AC and the startup settling delay have elapsed.
- **Wake.** Release standby while muted. Unmute once the wake delay has elapsed and AC and audio are still qualified. A valid audio return while muted can resume playback after the minimum mute interval. After standby has been asserted, use the full wake sequence.
- **Silence.** Assert mute after the shorter inactivity timeout. Assert standby after the longer timeout and minimum mute-to-standby interval. Keep monitoring AC and audio.
- **AC loss.** Check before any wake or unmute transition. Assert mute on the first foreground service after timeout. If standby is released, assert it after the measured fault mute-to-standby interval. Finish this shutdown even if AC returns mid-sequence. Discard prior qualification and require a fresh AC run and settling interval before wake. Measure whether the MCU and amplifier controls remain powered long enough to finish.
- **Watchdog.** Use IWDG through the HSS board role. Record the reset cause before clearing flags. Refresh once from the foreground after a complete control iteration and GPIO update, including while safely waiting for AC or valid audio. Interrupts never feed it. Use measured worst-case loop time and the IWDG clock tolerance to choose the timeout.
- **Missing ADC front end.** First-board builds default to a muted protection-only mode. An explicit bench setting supplies fixed audio demand for sequence tests after the output circuit is cleared. Enable automatic wake only on boards with the ADC front end. Stale or invalid ADC data removes wake demand and mutes playback promptly. A healthy loop can keep the watchdog fed in this state.

## Implementation tasks

### 1. Create the HSS project and establish the board contract

- [ ] Create `CMakeLists.txt`, `cmake/arm-gcc-toolchain.cmake`, `boards/subwoofer_c011/`, `src/main.c`, and `hss.conf`. Use `hss_add_firmware(amplifier_power_controller BOARD subwoofer_c011 CONFIG hss.conf ...)`. Support an explicit local HSS source override and pin a clean C0-capable HSS revision once available.
- [ ] Use the HSS `stm32c011j6_minimal` example as a CubeMX reference. Generate the application board for STM32C011J6Mx with HSI, SysTick, and the verified GPIO map. Use HSS board sync for generated metadata. Initially leave the shared amplifier control pins undriven.
- [ ] Record the resolved GPIO mapping, actual assertion levels, reset behavior and scope results. Indicate where the existing board needs rework before control outputs can be enabled.
- [ ] Configure and build the firmware in `build/firmware` with ARM GCC and Ninja. Check ELF/BIN/HEX/MAP and flash/RAM sizes.

### 2. Implement AC supervision and the sequencer

- [ ] Add `src/ac_monitor.c` and `src/sequencer.c` with matching headers. Use a single 32-bit monotonic millisecond clock and unsigned elapsed-time arithmetic. The sequencer accepts current time, qualified AC and audio demand, and returns logical mute/standby commands. Keep GPIO pin levels in `src/board_io.c`.
- [ ] Instantiate `HSS_BOARD_EXTI_AC_SENSE_INPUT`. Register the timestamp callback before enabling EXTI and check both results. Keep the ISR bounded. Transfer timestamps through a small bounded queue or equivalent consistent handoff. Treat overflow as loss of qualification. Reject early glitches without refreshing the last accepted edge. Out-of-window late edges restart acquisition. Require consecutive valid intervals and expire the last accepted edge on timeout.
- [ ] Put timings in one application configuration. Start with **host/synthetic bench values** of a 7–12 ms valid interval, four consecutive valid intervals, 25 ms missing-pulse timeout, 500 ms rail settle, 100 ms wake delay and 20 ms minimum mute-to-standby interval. Measure actual pulse jitter, rail startup, hold-up and TDA7294 pin response before using these values on the populated board.
- [ ] Add `tests/test_ac_monitor.c` and `tests/test_sequencer.c`. Cover 50/60 Hz and tick rollover, stuck-high/low, glitches, timeout on the exact deadline, queue overflow, AC loss coincident with an unmute deadline, and AC return during fault shutdown. Check that the normal output trace is mute plus standby → mute only → play, and the loss trace is play → mute → standby.
- [ ] Verify with a native CMake/CTest build and then inject synthetic pulses at the MCU input on the bench. Measure elapsed time from the final valid edge to physical mute assertion, including GPIO and analog circuit response.

### 3. Integrate and verify watchdog recovery

- [ ] Enable CubeMX IWDG and declare `BOARD_ROLE_WATCHDOG IWDG`. Use `hss_watchdog_init()` and `hss_watchdog_refresh()`. Check generated startup so initialization has one owner. On initialization failure, hold safe outputs and enter the target error path.
- [ ] Verify recovery by stalling the foreground while interrupts continue. Check the reset cause and observe mute/standby through reset and requalification. Verify that the firmware can remain in standby indefinitely during normal no-AC or silent operation.

### 4. Implement audio detection after the analog input is ready

- [ ] Add `src/audio_detector.c` and `tests/test_audio_detector.c`. Use timer-paced ADC1 channel 12 and circular DMA in the board adapter. Start characterization at 2 kHz with 50 ms windows for the subwoofer band and match the analog bandwidth to the sampling rate. Use integer peak-to-peak over each window, independent attack/release thresholds and two consecutive above-threshold windows for wake. Reject stale DMA windows and sustained saturation. Set thresholds above measured idle noise and below the weakest intended audio signal.
- [ ] Start listening with proposed idle thresholds of 30 seconds to mute and five minutes to standby, measured from the last qualifying audio activity. Verify quiet bass, isolated spikes, window boundaries, sustained hum, signal return during the mute guard, and wake from standby. Scope detection and wake latency, including how much of the first note is lost.
- [ ] Complete the bench matrix on the populated board with the verified control circuit and ADC input before enabling automatic audio wake by default. Verify cold boot, rapid AC cycling, brief dropout, quiet input and watchdog reset. Record control-pin levels, rail behavior, and measured timing values alongside the board configuration.

## Planning verification

The bundled `stm32c0_minimal` HSS example configured and built with ARM GCC 14.2.1 and Ninja from a temporary copy. Its ELF reported 4,208 bytes of text, 12 bytes of data and 1,972 bytes of BSS. The local HSS checkout is at `3263c95` with STM32C0 additions in its working tree. That hash alone does not reproduce this build. The reference build verifies toolchain and family integration. Product behavior and electrical timing require board verification.
