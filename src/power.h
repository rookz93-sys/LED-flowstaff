#pragma once

#include "config.h"
#include <esp_sleep.h>
#include "driver/rtc_io.h"

void fadeOut();
void goToSleep();
void bootAnimation();
void savePrefs();
void loadPrefs();
