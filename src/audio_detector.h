#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool valid;
    bool present;
} AudioStatus;

typedef struct {
    uint32_t window_ms;
    uint8_t attack_windows;
    AudioStatus status;
} AudioDetector;

void audio_detector_window(AudioDetector *detector, uint32_t now_ms,
                           uint16_t peak_to_peak, bool saturated);
AudioStatus audio_detector_status(AudioDetector *detector, uint32_t now_ms);
