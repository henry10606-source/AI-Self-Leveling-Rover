#pragma once
// Put only the private #define settings in config.local.h (gitignored).
#if __has_include("config.local.h")
#include "config.local.h"
#else
#define WIFI_SSID "YOUR_2.4GHz_SSID"
#define WIFI_PASS "YOUR_WIFI_PASSWORD"
#define SERVER_HOST "192.168.1.100"
#define SERVER_PORT 5000
#define MIC_PRESET 0 // 0/1 analog 8/16 kHz; 2/3 digital PDM 8/16 kHz
#define TRIGGER_VOL 7000
#define RECORD_SECONDS 5
#define BUZZER_PIN -1 // REQUIRED: verify a PWM-capable Arduino pin, then set
#define BUZZER_ACTIVE false // passive buzzer required for melody
#define BUZZER_ACTIVE_HIGH true
#endif

// Enable only with a verified amplifier connected to the board audio output.
#ifndef USE_BOARD_SPEAKER
#define USE_BOARD_SPEAKER 0
#endif
