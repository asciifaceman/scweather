#pragma once

#include <Arduino.h>

#if __has_include("local_config.h")
#include "local_config.h"
#endif

#ifndef DEVICE_HOSTNAME
#define DEVICE_HOSTNAME "scweather"
#endif

#ifndef SCWIFI_SSID
#define SCWIFI_SSID ""
#endif

#ifndef SCWIFI_PASSWORD
#define SCWIFI_PASSWORD ""
#endif

#ifndef WIFI_CONNECT_TIMEOUT_MS
#define WIFI_CONNECT_TIMEOUT_MS 15000UL
#endif

#ifndef FALLBACK_AP_SSID
#define FALLBACK_AP_SSID "SCWeather-Setup"
#endif

#ifndef FALLBACK_AP_PASSWORD
#define FALLBACK_AP_PASSWORD "weather123"
#endif

#ifndef WS5_UART_RX_PIN
#define WS5_UART_RX_PIN 17
#endif

#ifndef WS5_UART_TX_PIN
#define WS5_UART_TX_PIN 16
#endif

#ifndef WS5_UART_BAUD
#define WS5_UART_BAUD 9600
#endif

#ifndef WS5_FRAME_BUFFER_SIZE
#define WS5_FRAME_BUFFER_SIZE 256
#endif

#ifndef WS5_FRAME_IDLE_FLUSH_MS
#define WS5_FRAME_IDLE_FLUSH_MS 250UL
#endif

#ifndef WS5_ACTIVITY_LED_PIN
#define WS5_ACTIVITY_LED_PIN 2
#endif

#ifndef WS5_ACTIVITY_LED_PULSE_MS
#define WS5_ACTIVITY_LED_PULSE_MS 40UL
#endif

#ifndef WS5_ACTIVITY_LED_ACTIVE_HIGH
#define WS5_ACTIVITY_LED_ACTIVE_HIGH 1
#endif

#ifndef WEB_SERVER_PORT
#define WEB_SERVER_PORT 80
#endif

#ifndef WEB_REFRESH_INTERVAL_MS
#define WEB_REFRESH_INTERVAL_MS 5000UL
#endif
