#include "oled.h"
#include "../board_config.h"

static const int SCREEN_WIDTH  = 128;   // [pixel]
static const int SCREEN_HEIGHT = 64;
static const int OLED_RESET    = -1;    // no reset pin (shares the board reset)

Oled::Oled() : device_(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET) {}

bool Oled::begin() {
  Wire.setClock(400 * 1000);
  const bool ok = device_.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDRESS);
  device_.clearDisplay();
  delay(100);

  device_.setTextSize(1);                 // normal 1:1 pixel scale
  device_.setTextColor(SSD1306_WHITE);
  device_.setCursor(0, 0);
  device_.println(F("Display Initialize"));

  delay(100);
  device_.display();
  return ok;
}

void Oled::setPower(bool on) {
  if (on == power_on_) return;
  device_.ssd1306_command(on ? SSD1306_DISPLAYON : SSD1306_DISPLAYOFF);
  power_on_ = on;
}

// The library's begin() sequence without "display off" first, so a display that
// is fine does not blink: each command sets a value it already has. A display
// that was reset (supply dip) is set up again; its RAM is redrawn every frame.
// 128x64, internal charge pump (SSD1306_SWITCHCAPVCC).
void Oled::refreshSettings() {
  static const uint8_t SETTINGS[] = {
    SSD1306_SETDISPLAYCLOCKDIV, 0x80,
    SSD1306_SETMULTIPLEX, SCREEN_HEIGHT - 1,
    SSD1306_SETDISPLAYOFFSET, 0x00,
    SSD1306_SETSTARTLINE | 0x0,
    SSD1306_CHARGEPUMP, 0x14,
    SSD1306_MEMORYMODE, 0x00,
    SSD1306_SEGREMAP | 0x1,
    SSD1306_COMSCANDEC,
    SSD1306_SETCOMPINS, 0x12,
    SSD1306_SETCONTRAST, 0xCF,
    SSD1306_SETPRECHARGE, 0xF1,
    SSD1306_SETVCOMDETECT, 0x40,
    SSD1306_DISPLAYALLON_RESUME,
    SSD1306_NORMALDISPLAY,
    SSD1306_DEACTIVATE_SCROLL,
  };
  for (uint8_t c : SETTINGS) device_.ssd1306_command(c);
  device_.ssd1306_command(power_on_ ? SSD1306_DISPLAYON : SSD1306_DISPLAYOFF);   // Sleep stays off
}

void Oled::print(const char lines[ROWS][COLS]) {
  print_time_.start();
  const unsigned long now = millis();
  if (now - refresh_ms_ >= REFRESH_MS) {
    refresh_ms_ = now;
    refreshSettings();
  }
  device_.clearDisplay();
  device_.setCursor(0, 0);                // top-left corner
  for (int i = 0; i < ROWS; i++) device_.println(lines[i]);
  device_.display();
  print_time_.stop();
}
