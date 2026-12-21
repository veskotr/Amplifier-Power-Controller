#pragma once

#include "audio_detector.h"

typedef struct {
    bool mute;
    bool standby;
} AmpOutputs;

typedef enum {
    AMP_WAIT_AC,
    AMP_SETTLING,
    AMP_STANDBY,
    AMP_WAKING,
    AMP_PLAYING,
    AMP_MUTED,
    AMP_AC_SHUTDOWN
} AmpState;

typedef struct {
    AmpState state;
    uint32_t since_ms;
    uint32_t released_ms;
    uint32_t last_audio_ms;
    bool reset_ac;
} Sequencer;

AmpOutputs sequencer_step(Sequencer *seq, uint32_t now_ms, bool ac, AudioStatus audio);
bool sequencer_take_ac_reset(Sequencer *seq);
