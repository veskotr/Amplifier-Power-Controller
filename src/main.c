#include "audio_adc.h"
#include "board_io.h"
#include "hss_board_watchdog.h"
#include "hss_platform.h"
#include "iwdg.h"
#include "main.h"

#define WATCHDOG_FEED_MS 20U

/* 500 ms nominal at 32 kHz LSI. */
IWDG_HandleTypeDef hiwdg = {
    .Instance = IWDG,
    .Init = {
        .Prescaler = IWDG_PRESCALER_32,
        .Reload = 499U,
        .Window = IWDG_WINDOW_DISABLE,
    },
};

static Sequencer sequencer;
volatile uint32_t amplifier_reset_flags;

static void stop_in_standby(void)
{
    board_amp_apply((AmpOutputs){.mute = true, .standby = true});
    Error_Handler();
}

int main(void)
{
    amplifier_reset_flags = RCC->CSR2;
    __HAL_RCC_CLEAR_RESET_FLAGS();

    if (hss_platform_init() != HSS_OK) {
        Error_Handler();
    }
    board_amp_init();
    if (hss_watchdog_init() != HSS_OK || board_ac_init() != HSS_OK || !audio_adc_start()) {
        stop_in_standby();
    }

    uint32_t last_feed = HAL_GetTick();
    for (;;) {
        AudioStatus audio = audio_adc_status();
        uint32_t now;
        bool ac_present = board_ac_present(&now);
        board_amp_apply(sequencer_step(&sequencer, now, ac_present, audio));
        if (sequencer_take_ac_reset(&sequencer)) {
            board_ac_reset();
        }
        if (now - last_feed >= WATCHDOG_FEED_MS) {
            if (hss_watchdog_refresh() != HSS_OK) {
                stop_in_standby();
            }
            last_feed = now;
        }
        __WFI();
    }
}
