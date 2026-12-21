#include "sequencer.h"
#include "settings.h"

static void enter(Sequencer *seq, AmpState state, uint32_t now_ms)
{
    seq->state = state;
    seq->since_ms = now_ms;
}

static bool standby_asserted(AmpState state)
{
    return state == AMP_WAIT_AC || state == AMP_SETTLING || state == AMP_STANDBY;
}

AmpOutputs sequencer_step(Sequencer *seq, uint32_t now_ms, bool ac, AudioStatus audio)
{
    uint32_t elapsed = now_ms - seq->since_ms;
    bool audio_present = audio.valid && audio.present;
    if (audio_present) {
        seq->last_audio_ms = now_ms;
    }
    uint32_t silence = now_ms - seq->last_audio_ms;

    if (seq->state == AMP_AC_SHUTDOWN) {
        if (elapsed >= MUTE_GUARD_MS) {
            enter(seq, AMP_WAIT_AC, now_ms);
            seq->reset_ac = true;
        }
    } else if (!ac) {
        if (standby_asserted(seq->state)) {
            enter(seq, AMP_WAIT_AC, now_ms);
        } else {
            enter(seq, AMP_AC_SHUTDOWN, now_ms);
        }
    } else {
        switch (seq->state) {
        case AMP_WAIT_AC:
            enter(seq, AMP_SETTLING, now_ms);
            break;
        case AMP_SETTLING:
            if (elapsed < RAIL_SETTLE_MS) {
                break;
            }
            enter(seq, AMP_STANDBY, now_ms);
            /* The first audio wake can start as soon as the rails settle. */
            /* fall through */
        case AMP_STANDBY:
            if (audio_present) {
                seq->released_ms = now_ms;
                enter(seq, AMP_WAKING, now_ms);
            }
            break;
        case AMP_WAKING:
            if (!audio_present) {
                enter(seq, AMP_MUTED, now_ms);
            } else if (elapsed >= WAKE_DELAY_MS) {
                enter(seq, AMP_PLAYING, now_ms);
            }
            break;
        case AMP_PLAYING:
            if (!audio.valid || silence >= SILENCE_MUTE_MS) {
                enter(seq, AMP_MUTED, now_ms);
            }
            break;
        case AMP_MUTED:
            if (elapsed >= MUTE_GUARD_MS) {
                if (audio_present && now_ms - seq->released_ms >= WAKE_DELAY_MS) {
                    enter(seq, AMP_PLAYING, now_ms);
                } else if (!audio.valid || silence >= SILENCE_STANDBY_MS) {
                    enter(seq, AMP_STANDBY, now_ms);
                }
            }
            break;
        case AMP_AC_SHUTDOWN:
            break;
        }
    }

    return (AmpOutputs){
        .mute = seq->state != AMP_PLAYING,
        .standby = standby_asserted(seq->state),
    };
}

bool sequencer_take_ac_reset(Sequencer *seq)
{
    bool pending = seq->reset_ac;
    seq->reset_ac = false;
    return pending;
}
