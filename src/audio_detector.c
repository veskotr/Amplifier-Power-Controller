#include "audio_detector.h"
#include "settings.h"

void audio_detector_window(AudioDetector *detector, uint32_t now_ms,
                           uint16_t peak_to_peak, bool saturated)
{
    audio_detector_status(detector, now_ms);
    detector->window_ms = now_ms;
    if (saturated) {
        detector->attack_windows = 0;
        detector->status = (AudioStatus){0};
        return;
    }

    detector->status.valid = true;
    if (detector->status.present) {
        detector->status.present = peak_to_peak > AUDIO_RELEASE_COUNTS;
        detector->attack_windows = 0;
    } else if (peak_to_peak >= AUDIO_WAKE_COUNTS) {
        detector->status.present = ++detector->attack_windows >= AUDIO_WAKE_WINDOWS;
    } else {
        detector->attack_windows = 0;
    }
}

AudioStatus audio_detector_status(AudioDetector *detector, uint32_t now_ms)
{
    if (now_ms - detector->window_ms >= AUDIO_STALE_MS) {
        detector->attack_windows = 0;
        detector->status = (AudioStatus){0};
    }
    return detector->status;
}
