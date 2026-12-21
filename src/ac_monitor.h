#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t last_edge_ms;
    uint8_t good_intervals;
    bool seen_edge;
    bool lost_lock;
} AcMonitor;

void ac_monitor_reset(AcMonitor *monitor);
void ac_monitor_edge(AcMonitor *monitor, uint32_t edge_ms);
bool ac_monitor_present(AcMonitor *monitor, uint32_t now_ms);
