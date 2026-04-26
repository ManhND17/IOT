#ifndef MQTT_MANAGER_H
#define MQTT_MANAGER_H

#include <PubSubClient.h>

// Callback type for incoming MQTT commands
typedef void (*MqttCommandCb)(const char* topic, const char* payload);

void initMqtt(MqttCommandCb cb);  // Setup server + callback
void ensureMqtt();                // Non-blocking reconnect + loop
void mqttPublish(const char* suffix, const char* payload);  // Publish to {base}/{suffix}

// Expose client for BlynkTask WiFi check
bool isMqttConnected();

#endif // MQTT_MANAGER_H
