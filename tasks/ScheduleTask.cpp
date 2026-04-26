#include "ScheduleTask.h"
#include "../core/SharedResources.h"
#include "../config/config.h"
#include <Preferences.h>
#include <time.h>
#include <Arduino.h>

// ── Schedule state (protected by critical section for simple types) ──
static volatile bool s_active  = false;
static volatile int  s_hour    = -1;
static volatile int  s_minute  = -1;
static bool          s_triggered = false;   // prevent re-firing in same minute

// ── NVS persistence ────────────────────────────────────────────
static void _saveToNVS() {
    Preferences prefs;
    prefs.begin("alarm", false);
    prefs.putBool("active", s_active);
    prefs.putInt("h", s_hour);
    prefs.putInt("m", s_minute);
    prefs.end();
}

static void _loadFromNVS() {
    Preferences prefs;
    prefs.begin("alarm", true);    // read-only
    s_active = prefs.getBool("active", false);
    s_hour   = prefs.getInt("h",  -1);
    s_minute = prefs.getInt("m",  -1);
    prefs.end();
    Serial.printf("[Schedule] Loaded from NVS: active=%d, time=%02d:%02d\n",
                  s_active, s_hour, s_minute);
}

// ── Public API (called from MqttTask callback) ─────────────────
void scheduleSetActive(bool active) {
    s_active = active;
    _saveToNVS();
    Serial.printf("[Schedule] %s\n", active ? "ACTIVATED" : "DEACTIVATED");
}

void scheduleSetTime(int hour, int minute) {
    s_hour   = hour;
    s_minute = minute;
    _saveToNVS();
    Serial.printf("[Schedule] Set time to %02d:%02d\n", hour, minute);
}

// ─────────────────────────────────────────────────────────────
//  ScheduleTask — Priority 1 (lowest)
//
//  Responsibilities:
//    1. Sync NTP time once after WiFi is up
//    2. Check every second if schedule time is reached
//    3. Fire EVT_SCHEDULE_ARM into eventQueue if match
//    4. Persist schedule to NVS on change
// ─────────────────────────────────────────────────────────────
void scheduleTask(void* pvParameters) {
    _loadFromNVS();

    // Configure NTP (non-blocking — time syncs in background)
    configTime(NTP_GMT_OFFSET, NTP_DST_OFFSET, NTP_SERVER1, NTP_SERVER2);
    Serial.println("[Schedule] NTP configured.");

    int lastPrintedSec = -1;

    for (;;) {
        struct tm ti;

        // getLocalTime with 10ms timeout — returns false immediately
        // if NTP not yet synced; does NOT block for 5 seconds
        if (!getLocalTime(&ti, 10)) {
            // NTP not ready yet — print warning every 5s
            static unsigned long lastWarn = 0;
            if (millis() - lastWarn > 5000) {
                Serial.println("[Schedule] Waiting for NTP sync...");
                lastWarn = millis();
            }
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }

        // Debug: print time every second
        if (ti.tm_sec != lastPrintedSec) {
            Serial.printf("[Schedule] %02d:%02d:%02d | Alarm=%02d:%02d | Active=%s\n",
                          ti.tm_hour, ti.tm_min, ti.tm_sec,
                          s_hour, s_minute,
                          s_active ? "YES" : "NO");
            lastPrintedSec = ti.tm_sec;
        }

        // Check schedule
        if (s_active && s_hour >= 0 && s_minute >= 0
            && ti.tm_hour == s_hour && ti.tm_min == s_minute)
        {
            if (!s_triggered) {
                Serial.println("[Schedule] >>> Time match! Firing arm event.");
                SystemEvent_t evt;
                evt.type = EVT_SCHEDULE_ARM;
                xQueueSend(eventQueue, &evt, 0);
                s_triggered = true;
            }
        } else {
            s_triggered = false;   // Reset for next minute
        }

        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
