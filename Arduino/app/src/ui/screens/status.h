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

// Accelerometer and gyro: raw sensor values, or with the calibration applied
class AccGyroScreen : public InfoScreen {
public:
  AccGyroScreen(const char* title, bool calibrated) : InfoScreen(title), calibrated_(calibrated) {}
  void render(Frame& f, const UiContext& ctx, char blink) override;
private:
  bool calibrated_;
};

class MagTempScreen : public InfoScreen {
public:
  using InfoScreen::InfoScreen;
  void render(Frame& f, const UiContext& ctx, char blink) override;
};

class ImuCalibStatusScreen : public InfoScreen {
public:
  using InfoScreen::InfoScreen;
  void render(Frame& f, const UiContext& ctx, char blink) override;
};

class AttEstScreen : public InfoScreen {
public:
  using InfoScreen::InfoScreen;
  void render(Frame& f, const UiContext& ctx, char blink) override;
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
