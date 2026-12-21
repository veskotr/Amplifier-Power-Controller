#include "ac_monitor.h"
#include "settings.h"

void ac_monitor_reset(AcMonitor *monitor)
{
    *monitor = (AcMonitor){0};
}

void ac_monitor_edge(AcMonitor *monitor, uint32_t edge_ms)
{
    uint32_t interval = edge_ms - monitor->last_edge_ms;
    if (monitor->seen_edge) {
        if (interval < AC_MIN_INTERVAL_MS) {
            return;
        }
        if (interval > AC_MAX_INTERVAL_MS) {
            monitor->lost_lock |= monitor->good_intervals == AC_GOOD_INTERVALS;
            monitor->good_intervals = 0;
        } else if (monitor->good_intervals < AC_GOOD_INTERVALS) {
            ++monitor->good_intervals;
        }
    }
    monitor->last_edge_ms = edge_ms;
    monitor->seen_edge = true;
}

bool ac_monitor_present(AcMonitor *monitor, uint32_t now_ms)
{
    if (monitor->lost_lock || now_ms - monitor->last_edge_ms >= AC_TIMEOUT_MS) {
        ac_monitor_reset(monitor);
    }
    return monitor->good_intervals == AC_GOOD_INTERVALS;
}
