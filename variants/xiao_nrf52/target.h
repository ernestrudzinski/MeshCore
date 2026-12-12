#pragma once

#define RADIOLIB_STATIC_ONLY 1
#include <RadioLib.h>
#include <helpers/radiolib/RadioLibWrappers.h>
#include <XiaoNrf52Board.h>
#include <helpers/radiolib/CustomSX1262Wrapper.h>
#include <helpers/AutoDiscoverRTCClock.h>
#include <helpers/ArduinoHelpers.h>
#include <helpers/sensors/EnvironmentSensorManager.h>

#ifdef DISPLAY_CLASS
  #ifdef SSD1309_RESET_PIN
    #include <helpers/ui/U8g2Display.h>
  #else
    #include <helpers/ui/NullDisplayDriver.h>
  #endif
  #include <helpers/ui/MomentaryButton.h>
  #include <UITask.h>

  extern DISPLAY_CLASS display;
  #ifdef PIN_USER_BTN
    extern MomentaryButton user_btn;
  #endif
  extern UITask ui_task;
#endif

extern XiaoNrf52Board board;
extern WRAPPER_CLASS radio_driver;
extern AutoDiscoverRTCClock rtc_clock;
extern EnvironmentSensorManager sensors;

bool radio_init();
mesh::LocalIdentity radio_new_identity();

