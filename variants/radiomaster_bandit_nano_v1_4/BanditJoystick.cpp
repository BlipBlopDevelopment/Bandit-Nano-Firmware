#include "BanditJoystick.h"

static int iabsInt(int v) {
  return (v < 0) ? -v : v;
}

BanditJoystick::BanditJoystick(uint32_t debounceMs, uint32_t longPressMs)
    : _debounceMs(debounceMs),
      _longPressMs(longPressMs),
      _lastAdcRaw(JOY_ADC_IDLE),
      _candidateDir(JoyEvent::NONE),
      _candidateSinceMs(0),
      _stableDir(JoyEvent::NONE),
      _enterDownMs(0),
      _enterLongFired(false) {
  setCalibrationValues(JOY_ADC_UP, JOY_ADC_DOWN, JOY_ADC_LEFT,
                       JOY_ADC_RIGHT, JOY_ADC_ENTER, JOY_ADC_IDLE);
}

void BanditJoystick::setCalibrationValues(int up, int down, int left,
                                          int right, int enter, int idle) {
  _refVal[0] = up;
  _refVal[1] = down;
  _refVal[2] = left;
  _refVal[3] = right;
  _refVal[4] = enter;
  _refVal[5] = idle;
  recomputeBands();
}

void BanditJoystick::recomputeBands() {
  // Adaptive neighbor-midpoint bands with a 20% dead-zone guard around each midpoint,
  // capped at +/-260 counts to reject noise spikes and mid-transition readings.
  static constexpr int MAX_HALF_BAND = 260;
  for (int i = 0; i < 6; ++i) {
    int closest = 4096;
    for (int j = 0; j < 6; ++j) {
      if (i == j) continue;
      int dist = iabsInt(_refVal[i] - _refVal[j]);
      if (dist < closest) closest = dist;
    }
    int band = (closest * 40) / 100;
    if (band > MAX_HALF_BAND) band = MAX_HALF_BAND;
    _halfBand[i] = band;
  }
}

JoyEvent BanditJoystick::classifyAdc(int adcValue) const {
  if (adcValue < 0 || adcValue > 4095) {
    return JoyEvent::NONE;
  }
  static const JoyEvent kMap[6] = {
      JoyEvent::UP, JoyEvent::DOWN, JoyEvent::LEFT,
      JoyEvent::RIGHT, JoyEvent::ENTER, JoyEvent::NONE
  };
  int bestIdx = -1;
  int bestDiff = 4096;
  for (int i = 0; i < 6; ++i) {
    int diff = iabsInt(adcValue - _refVal[i]);
    if (diff < bestDiff) {
      bestDiff = diff;
      bestIdx = i;
    }
  }
  if (bestIdx >= 0 && bestDiff <= _halfBand[bestIdx]) {
    return kMap[bestIdx];
  }
  return JoyEvent::NONE;
}

JoyEvent BanditJoystick::poll(int adcValue, uint32_t nowMs) {
  _lastAdcRaw = adcValue;
  JoyEvent raw = classifyAdc(adcValue);

  if (raw != _candidateDir) {
    _candidateDir = raw;
    _candidateSinceMs = nowMs;
    return JoyEvent::NONE;
  }

  uint32_t heldMs = nowMs - _candidateSinceMs;
  if (heldMs < _debounceMs) {
    return JoyEvent::NONE;
  }

  // Candidate direction has stabilized past debounce window
  if (_candidateDir != _stableDir) {
    JoyEvent prev = _stableDir;
    _stableDir = _candidateDir;

    if (_stableDir == JoyEvent::ENTER) {
      _enterDownMs = _candidateSinceMs;
      _enterLongFired = false;
      return JoyEvent::NONE;
    }

    if (prev == JoyEvent::ENTER) {
      bool wasShort = !_enterLongFired;
      _enterDownMs = 0;
      _enterLongFired = false;
      if (wasShort) {
        return JoyEvent::ENTER;
      }
      return JoyEvent::NONE;
    }

    return _stableDir;
  }

  // Sustained ENTER press triggers one-shot long-press event
  if (_stableDir == JoyEvent::ENTER && !_enterLongFired) {
    if ((nowMs - _enterDownMs) >= _longPressMs) {
      _enterLongFired = true;
      return JoyEvent::ENTER_LONG;
    }
  }

  return JoyEvent::NONE;
}
