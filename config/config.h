#ifndef CONFIG_H
#define CONFIG_H

// =============================================================
//  Blynk — MUST be defined before BlynkSimpleEsp32.h
// =============================================================
#define BLYNK_TEMPLATE_ID   "TMPL6TqH7uSOy"
#define BLYNK_TEMPLATE_NAME "Anti Theft Scale"
#define BLYNK_AUTH_TOKEN    "PUTUmi6KlFt1qXsqwbeurgzBAx_ZU7Lu"
#define BLYNK_PRINT         Serial

// =============================================================
//  WiFi
// =============================================================
#define WIFI_SSID  "Milo"
#define WIFI_PASS  "12345622"

// =============================================================
//  MQTT  (topics built at runtime: chongtrom/{MAC}/xxx)
// =============================================================
#define MQTT_BROKER                 "broker.hivemq.com"
#define MQTT_PORT                   1883
#define MQTT_RECONNECT_INTERVAL_MS  5000UL

// =============================================================
//  NTP
// =============================================================
#define NTP_SERVER1      "pool.ntp.org"
#define NTP_SERVER2      "time.google.com"
#define NTP_GMT_OFFSET   (7L * 3600L)
#define NTP_DST_OFFSET   0

// =============================================================
//  Hardware Pins  (from sketch_apr16a.ino)
// =============================================================
#define PIN_LED_RED      13
#define PIN_LED_GREEN    12
#define PIN_BUZZER       27
#define PIN_BUTTON       0      // GPIO0 = Boot button
#define PIN_HX711_DOUT   4
#define PIN_HX711_SCK    5

// =============================================================
//  Load Cell
// =============================================================
#define LOADCELL_CALIB_FACTOR   -231.15f
#define WEIGHT_THRESHOLD_G       10.0f
#define WEIGHT_EMA_ALPHA          0.2f
#define WEIGHT_ABSENT_DELAY_MS   2000UL

// =============================================================
//  Blynk Virtual Pins
// =============================================================
#define VPIN_ARM_SWITCH   V0
#define VPIN_STATUS_TEXT  V1
#define VPIN_WEIGHT       V2

// =============================================================
//  FreeRTOS Tasks
// =============================================================
#define SENSOR_TASK_STACK       4096
#define MQTT_TASK_STACK         8192
#define BLYNK_TASK_STACK        8192
#define SCHEDULE_TASK_STACK     4096

#define SENSOR_TASK_PRIORITY    3
#define BLYNK_TASK_PRIORITY     2
#define MQTT_TASK_PRIORITY      2
#define SCHEDULE_TASK_PRIORITY  1

#define EVENT_QUEUE_SIZE    10
#define BLYNK_QUEUE_SIZE     5

#endif // CONFIG_H