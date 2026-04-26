#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

void initWifi();      // Start WiFi connection (non-blocking)
void ensureWifi();    // Call periodically: reconnects if dropped

#endif // WIFI_MANAGER_H
