#pragma once

#include <stdint.h>

#include "variant.h"

enum class JoyEvent : uint8_t {
  NONE = 0,
  UP,
  DOWN,
  LEFT,
  RIGHT,
  ENTER,
  ENTER_LONG
};

// 5-way analog resistor-ladder joystick driver for GPIO 39 (ADC1_CH3).
// Uses neighbor-midpoint adaptive deadbands, software debouncing, edge triggering,
// and short-click-on-release vs long-press (>= 900 ms) detection for ENTER.
class BanditJoystick {
public:
  BanditJoystick(uint32_t debounceMs = JOY_DEBOUNCE_MS,
                 uint32_t longPressMs = JOY_LONG_PRESS_MS);

  // Override calibrated reference values (order: UP, DOWN, LEFT, RIGHT, ENTER, IDLE).
  // Automatically recomputes midpoint thresholds.
  void setCalibrationValues(int up, int down, int left, int right, int enter, int idle);

  // Classifies a single ADC reading into a raw direction (NONE for IDLE or dead zone).
  JoyEvent classifyAdc(int adcValue) const;

  // Stateful debounced polling; returns one-shot events.
  JoyEvent poll(int adcValue, uint32_t nowMs);

  // Diagnostics
  int getLastAdcRaw() const { return _lastAdcRaw; }
  JoyEvent getStableDirection() const { return _stableDir; }
  int getDeadbandMargin(int idx) const { return (idx >= 0 && idx < 6) ? _halfBand[idx] : 0; }

private:
  int _refVal[6];    // [0]=UP, [1]=DOWN, [2]=LEFT, [3]=RIGHT, [4]=ENTER, [5]=IDLE
  int _halfBand[6];  // Adaptive neighbor-midpoint tolerance with dead-zone guard
  uint32_t _debounceMs;
  uint32_t _longPressMs;
  int _lastAdcRaw;
  JoyEvent _candidateDir;
  uint32_t _candidateSinceMs;
  JoyEvent _stableDir;
  uint32_t _enterDownMs;
  bool _enterLongFired;

  void recomputeBands();
};
