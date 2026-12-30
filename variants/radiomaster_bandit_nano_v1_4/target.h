#pragma once

#define RADIOLIB_STATIC_ONLY 1
#include "variant.h"

#include <RadioLib.h>
#include <helpers/AutoDiscoverRTCClock.h>
#include <helpers/SensorManager.h>

#include "BanditDisplay.h"
#include "BanditNanoBoard.h"
#include "BanditSX1276.h"
#include "UITask.h"

extern BanditNanoBoard board;
extern BanditSX1276 radio;
extern WRAPPER_CLASS radio_driver;
extern AutoDiscoverRTCClock rtc_clock;
extern SensorManager sensors;
extern DISPLAY_CLASS display;
extern UITask ui_task;

bool radio_init();
mesh::LocalIdentity radio_new_identity();
