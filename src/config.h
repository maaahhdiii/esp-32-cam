#ifndef CONFIG_H
#define CONFIG_H

// WiFi Configuration
// STA Mode (connect to phone hotspot)
#define WIFI_STA_SSID "Flybox-8A69A4"
#define WIFI_STA_PASS "TVnQGXAT3Mr2"

// AP Mode (fallback if STA fails)
#define WIFI_AP_SSID "pandaeye"
#define WIFI_AP_PASS "panda1206"

// Static IP for STA mode (router connection)
#define STATIC_IP IPAddress(192, 168, 1, 200)
#define GATEWAY   IPAddress(192, 168, 1, 1)
#define SUBNET    IPAddress(255, 255, 255, 0)
#define DNS       IPAddress(192, 168, 1, 1)

// Web Server
#define WEB_PORT 80

// Camera Flash LED
#define FLASH_LED_PIN 4

#endif
