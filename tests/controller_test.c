#include "ac_monitor.h"
#include "audio_detector.h"
#include "sequencer.h"
#include "settings.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

static void test_ac(uint32_t first, uint32_t interval)
{
    AcMonitor ac = {0};
    ac_monitor_edge(&ac, first);
    for (uint32_t i = 1; i <= AC_GOOD_INTERVALS; ++i) {
        CHECK(!ac_monitor_present(&ac, first + i * interval));
        ac_monitor_edge(&ac, first + i * interval);
    }
    uint32_t last = first + AC_GOOD_INTERVALS * interval;
    ac_monitor_edge(&ac, last + 1);
    CHECK(ac_monitor_present(&ac, last + AC_TIMEOUT_MS - 1));
    CHECK(!ac_monitor_present(&ac, last + AC_TIMEOUT_MS));
    ac_monitor_edge(&ac, last + AC_TIMEOUT_MS + 1);
    CHECK(!ac_monitor_present(&ac, last + AC_TIMEOUT_MS + 1));
}

static void test_ac_backlog_and_restart(void)
{
    AcMonitor ac = {0};
    for (uint32_t t = 0; t <= AC_GOOD_INTERVALS * 10U; t += 10U) {
        ac_monitor_edge(&ac, t);
    }
    CHECK(ac_monitor_present(&ac, AC_GOOD_INTERVALS * 10U));

    uint32_t late = AC_GOOD_INTERVALS * 10U + AC_TIMEOUT_MS;
    for (uint32_t i = 0; i <= AC_GOOD_INTERVALS; ++i) {
        ac_monitor_edge(&ac, late + i * 10U);
    }
    CHECK(!ac_monitor_present(&ac, late + AC_GOOD_INTERVALS * 10U));
    CHECK(!ac_monitor_present(&ac, late + AC_GOOD_INTERVALS * 10U));
    ac_monitor_reset(&ac);
    CHECK(!ac_monitor_present(&ac, 0));
}

static void step(Sequencer *seq, uint32_t t, bool ac, bool valid,
                 bool signal, bool mute, bool standby)
{
    AmpOutputs out = sequencer_step(seq, t, ac, (AudioStatus){valid, signal});
    CHECK(out.mute == mute);
    CHECK(out.standby == standby);
}

static uint32_t play(Sequencer *seq, uint32_t first)
{
    step(seq, first, true, true, true, true, true);
    step(seq, first + RAIL_SETTLE_MS - 1, true, true, true, true, true);
    uint32_t wake = first + RAIL_SETTLE_MS;
    step(seq, wake, true, true, true, true, false);
    step(seq, wake + WAKE_DELAY_MS - 1, true, true, true, true, false);
    step(seq, wake + WAKE_DELAY_MS, true, true, true, false, false);
    return wake + WAKE_DELAY_MS;
}

static void test_silence(void)
{
    Sequencer seq = {0};
    uint32_t playing = play(&seq, UINT32_MAX - 100U);
    uint32_t muted = playing + SILENCE_MUTE_MS;
    step(&seq, muted - 1, true, true, false, false, false);
    step(&seq, muted, true, true, false, true, false);
    step(&seq, muted + MUTE_GUARD_MS - 1, true, true, true, true, false);
    step(&seq, muted + MUTE_GUARD_MS, true, true, true, false, false);
    uint32_t silence = muted + MUTE_GUARD_MS;
    step(&seq, silence + SILENCE_MUTE_MS, true, true, false, true, false);
    step(&seq, silence + SILENCE_STANDBY_MS, true, true, false, true, true);
    step(&seq, silence + SILENCE_STANDBY_MS + 1, true, true, true, true, false);
}

static void test_faults(void)
{
    Sequencer seq = {0};
    step(&seq, 0, true, true, true, true, true);
    step(&seq, RAIL_SETTLE_MS, true, true, true, true, false);
    uint32_t loss = RAIL_SETTLE_MS + WAKE_DELAY_MS;
    step(&seq, loss, false, true, true, true, false);
    step(&seq, loss + 1, true, true, true, true, false);
    step(&seq, loss + MUTE_GUARD_MS, true, true, true, true, true);
    CHECK(sequencer_take_ac_reset(&seq));
    CHECK(!sequencer_take_ac_reset(&seq));

    uint32_t playing = play(&seq, loss + MUTE_GUARD_MS + 100);
    step(&seq, playing + 1, true, false, false, true, false);
    step(&seq, playing + 1 + MUTE_GUARD_MS, true, false, false, true, true);
}

static void test_audio(void)
{
    AudioDetector detector = {0};
    CHECK(!audio_detector_status(&detector, 0).valid);
    audio_detector_window(&detector, 50, 0, false);
    CHECK(audio_detector_status(&detector, 50).valid);
    CHECK(!audio_detector_status(&detector, 50).present);
    audio_detector_window(&detector, 100, AUDIO_WAKE_COUNTS, false);
    CHECK(!audio_detector_status(&detector, 100).present);
    audio_detector_window(&detector, 150, AUDIO_WAKE_COUNTS, false);
    CHECK(audio_detector_status(&detector, 150).present);
    audio_detector_window(&detector, 200, AUDIO_RELEASE_COUNTS + 1, false);
    CHECK(audio_detector_status(&detector, 200).present);
    audio_detector_window(&detector, 250, AUDIO_RELEASE_COUNTS, false);
    CHECK(!audio_detector_status(&detector, 250).present);
    audio_detector_window(&detector, 300, 4095, true);
    CHECK(!audio_detector_status(&detector, 300).valid);
    audio_detector_window(&detector, UINT32_MAX - 10U, 0, false);
    CHECK(!audio_detector_status(&detector, (uint32_t)(UINT32_MAX - 10U + AUDIO_STALE_MS)).valid);
}

int main(void)
{
    test_ac(0, 10);
    test_ac(UINT32_MAX - 16U, 8);
    test_ac_backlog_and_restart();
    test_silence();
    test_faults();
    test_audio();
    return EXIT_SUCCESS;
}
