#include "Sensor.h"
#include "../config/config.h"
#include <HX711.h>
#include <Arduino.h>

static HX711 scale;
static float s_emaWeight = 0.0f;
static bool  s_initialized = false;

void initSensor() {
    scale.begin(PIN_HX711_DOUT, PIN_HX711_SCK);
    scale.set_scale(LOADCELL_CALIB_FACTOR);
    scale.tare();   // Zero out the scale
    s_initialized = true;
    Serial.println("[SENSOR] HX711 ready, tared.");
}

bool isSensorReady() {
    return s_initialized && scale.is_ready();
}

float readWeightEMA() {
    if (!isSensorReady()) return -1.0f;

    // Read 1 sample only — avoids blocking multiple HX711 cycles
    float raw = scale.get_units(1);

    // Exponential Moving Average to smooth noise
    // alpha=0.2 → 80% previous value, 20% new sample
    s_emaWeight = (1.0f - WEIGHT_EMA_ALPHA) * s_emaWeight
                +          WEIGHT_EMA_ALPHA  * raw;

    return s_emaWeight;
}