#pragma once
// ======== Change these, then upload again ========

// Wi-Fi is only used to get the correct time. Leave WIFI_SSID empty ("") to skip
// Wi-Fi and set the clock from your computer instead (see README: settime.py).
// Put your Wi-Fi in src/secrets.h (copy src/secrets.example.h). That file stays off GitHub.
#if !defined(NO_SECRETS) && __has_include("secrets.h")  // the public download is built without it
#include "secrets.h"
#endif
#ifndef WIFI_SSID
#define WIFI_SSID ""
#define WIFI_PASS ""
#endif

// Default time zone (POSIX format); you can also pick one on the board in Settings > Clock. Common ones:
//   US Eastern  "EST5EDT,M3.2.0,M11.1.0"     US Central "CST6CDT,M3.2.0,M11.1.0"
//   US Mountain "MST7MDT,M3.2.0,M11.1.0"     US Pacific "PST8PDT,M3.2.0,M11.1.0"
//   Arizona     "MST7"                       UK         "GMT0BST,M3.5.0/1,M10.5.0"
#define TIMEZONE "CST6CDT,M3.2.0,M11.1.0"

#define USE_24_HOUR false  // default; also changeable in Settings > Clock

// Daily goal: a celebration plays the first time you reach it each day.
#define DAILY_GOAL 10
#define CELEBRATE_SECONDS 6

// Weekly goal (shown on the left). The weekly total resets at midnight every Sunday
// and on the 1st of the month. The MONTH total under it resets on the 1st.
#define WEEKLY_GOAL 50
#define WEEKLY_CELEBRATE_SECONDS 10

// Streak = days in a row you hit DAILY_GOAL. With this on, Saturdays and Sundays
// don't break the streak (but hitting the goal on a weekend still counts).
#define STREAK_SKIP_WEEKENDS true

// Button text
#define ADD_TEXT "CLOSED"
#define SUB_TEXT "UNDO"
