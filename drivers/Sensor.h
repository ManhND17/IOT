#ifndef SENSOR_H
#define SENSOR_H

void  initSensor();
float readWeightEMA();    // Returns EMA-filtered weight in grams; -1 if not ready
bool  isSensorReady();

#endif // SENSOR_H