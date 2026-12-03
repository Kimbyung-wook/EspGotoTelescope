#pragma once
#ifndef _UI_SCREENS_STATUS_H_
#define _UI_SCREENS_STATUS_H_
#include "widgets.h"

// Info screen : no cursor, click = back
class InfoScreen : public Screen {
public:
  explicit InfoScreen(const char* title) : title_(title) {}
  void onClick(ScreenManager& mgr, UiContext& /*ctx*/) override { mgr.pop(); }
protected:
  void renderTitle(Frame& f) { f.set(1, "*%s", title_); }
  const char* title_;
};

class GpsStatusScreen : public InfoScreen {
public:
  using InfoScreen::InfoScreen;
  void render(Frame& f, const UiContext& ctx, char blink) override;
};

// One sensor, a page the dial scrolls (6 rows at a time):
//   raw values (r), calibrated values (c), then the calibration in use
//   Accel : bias (b), scale (s), noise sd (sd)   Gyro : bias (b), noise sd (sd)
//   Mag   : offset (o), scale (s), then the field inclination (Dip, axis check)
class SensorScreen : public InfoScreen {
public:
  enum Kind { ACCEL, GYRO, MAG };
  static const int ROWS = 6;            // lines 2..7
  SensorScreen(const char* title, Kind kind) : InfoScreen(title), kind_(kind) {}
  void onEnter(UiContext& /*ctx*/) override { top_ = 0; }
  void onRotate(int delta, UiContext& ctx) override;
  void render(Frame& f, const UiContext& ctx, char blink) override;
  int lines() const { return kind_ == MAG ? 13 : (kind_ == ACCEL ? 15 : 12); }
private:
  Kind kind_;
  int top_ = 0;
};

class TempScreen : public InfoScreen {
public:
  using InfoScreen::InfoScreen;
  void render(Frame& f, const UiContext& ctx, char blink) override;
};

// Attitude estimator: rows 2..4 the estimators (the dial picks the one in use,
// Settings > Att filter; saved when leaving if changed), moving/static on the
// right; rows 5..7 roll, pitch, yaw of the one in use with their moving sd.
class AttEstScreen : public InfoScreen {
public:
  using InfoScreen::InfoScreen;
  void onEnter(UiContext& ctx) override { entered_with_ = ctx.state.cfg.att_filter; }
  void onRotate(int delta, UiContext& ctx) override;
  void onClick(ScreenManager& mgr, UiContext& ctx) override;
  void render(Frame& f, const UiContext& ctx, char blink) override;
private:
  int entered_with_ = 0;
};

// I2C devices that answered (the main loop scans while this is on top):
// address on the left, the known part on the right, dial scrolls
class I2cScanScreen : public InfoScreen {
public:
  using InfoScreen::InfoScreen;
  void onEnter(UiContext& /*ctx*/) override { top_ = 0; }
  void onRotate(int delta, UiContext& ctx) override;
  void tick(UiContext& ctx) override { ctx.state.i2c_scan_open = true; }
  void render(Frame& f, const UiContext& ctx, char blink) override;
  static const int ROWS = 6;          // lines 2..7
private:
  int top_ = 0;
};

class HealthScreen : public InfoScreen {
public:
  using InfoScreen::InfoScreen;
  void render(Frame& f, const UiContext& ctx, char blink) override;
};

class SleepScreen : public InfoScreen {
public:
  SleepScreen() : InfoScreen("Sleep") {}
  void tick(UiContext& ctx) override { ctx.state.display_off = true; }   // OLED off
  void render(Frame& f, const UiContext& ctx, char blink) override;
};

#endif // _UI_SCREENS_STATUS_H_
