#pragma once
#ifndef _ROTARY_DECODER_H_
#define _ROTARY_DECODER_H_
#include <Arduino.h>

/************************************/
// Rotary encoder decoding logic (no hardware access)
// - Called on every change of S1 or S2 with both pin levels.
// - Quadrature state = 2*S1 + S2. The KY-040 rests at 3 (both high, pull-ups)
//   and goes through the Gray code once per detent:
//     CW  (+1) : 3 -> 2 -> 0 -> 1 -> 3   (S2 falls first)
//     CCW (-1) : 3 -> 1 -> 0 -> 2 -> 3   (S1 falls first)
// - Each valid transition adds +-1; a bounce goes back and forth and cancels.
//   Back at rest, at least 2 net transitions in one direction make one step
//   (a fast turn may lose an edge or two).
// - Push button debounce
// Methods are called from ISRs, so they are kept in IRAM.
/************************************/
class RotaryDecoder {
public:
  static const unsigned long BUTTON_DEBOUNCE_MS = 500;
  static const int REST = 3;

  // Pin levels at start (the dial may not be at rest)
  void reset(int s1, int s2) { state_ = 2 * s1 + s2; sub_ = 0; }

  // s1, s2 : pin levels after a change of either pin.
  // Returns +1 (CW), -1 (CCW) or 0 (no complete detent yet).
  IRAM_ATTR int onChange(int s1, int s2) {
    // index = previous state * 4 + new state
    static const int8_t TRANSITION[16] = {
       0, +1, -1,  0,    // from 0 : 0->1 CW, 0->2 CCW
      -1,  0,  0, +1,    // from 1 : 1->0 CCW, 1->3 CW
      +1,  0,  0, -1,    // from 2 : 2->0 CW, 2->3 CCW
       0, -1, +1,  0,    // from 3 : 3->1 CCW, 3->2 CW
    };
    const int state = 2 * s1 + s2;
    sub_ += TRANSITION[state_ * 4 + state];
    state_ = state;
    if (state != REST) return 0;
    const int step = sub_ >= 2 ? +1 : (sub_ <= -2 ? -1 : 0);
    sub_ = 0;
    return step;
  }

  // Returns true when the press is accepted as a click.
  IRAM_ATTR bool onButton(unsigned long now_ms) {
    bool bounced = (now_ms - last_button_ms_) < BUTTON_DEBOUNCE_MS;
    last_button_ms_ = now_ms;
    return !bounced;
  }

private:
  int state_ = REST;
  int sub_ = 0;                    // net transitions since the last rest
  unsigned long last_button_ms_ = 0;
};

#endif // _ROTARY_DECODER_H_
