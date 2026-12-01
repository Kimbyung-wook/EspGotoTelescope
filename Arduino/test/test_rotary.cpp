#include <initializer_list>
#include "test_main.h"
#include "../app/src/input/rotary.h"

namespace {
// Feed pin levels "S1S2" one change at a time; returns the summed steps.
int feed(RotaryDecoder& d, std::initializer_list<const char*> levels) {
  int sum = 0;
  for (const char* l : levels) sum += d.onChange(l[0] - '0', l[1] - '0');
  return sum;
}
}

// KY-040 rests with both pins high; one detent runs through the whole Gray code.
TEST(decoder_cw_detent_is_plus_one) {
  RotaryDecoder d;
  CHECK(d.onChange(1, 0) == 0);    // S2 falls first
  CHECK(d.onChange(0, 0) == 0);
  CHECK(d.onChange(0, 1) == 0);
  CHECK(d.onChange(1, 1) == +1);   // back at rest : one step
}

TEST(decoder_ccw_detent_is_minus_one) {
  RotaryDecoder d;
  CHECK(feed(d, {"01", "00", "10", "11"}) == -1);   // S1 falls first
}

TEST(decoder_counts_every_detent_both_ways) {
  RotaryDecoder d;
  int sum = 0;
  for (int i = 0; i < 5; i++) sum += feed(d, {"10", "00", "01", "11"});
  CHECK(sum == 5);
  for (int i = 0; i < 3; i++) sum += feed(d, {"01", "00", "10", "11"});
  CHECK(sum == 2);
}

TEST(decoder_contact_bounce_cancels) {
  RotaryDecoder d;
  // S2 chatters when falling and when rising: back-and-forth transitions cancel
  CHECK(feed(d, {"10", "11", "10", "11", "10", "00", "01", "00", "01", "11", "01", "11"}) == +1);
}

TEST(decoder_half_turn_and_back_is_no_step) {
  RotaryDecoder d;
  CHECK(feed(d, {"10", "00", "10", "11"}) == 0);    // turned halfway, let go
  CHECK(feed(d, {"10", "11"}) == 0);                // only touched
}

TEST(decoder_fast_turn_with_lost_edges_still_counts) {
  RotaryDecoder d;
  // "00" -> "11" changes both pins at once (an edge was missed): +2 of 4 is enough
  CHECK(feed(d, {"10", "00", "11"}) == +1);
  CHECK(feed(d, {"01", "00", "11"}) == -1);
}

TEST(decoder_starts_from_the_pins_at_reset) {
  RotaryDecoder d;
  d.reset(0, 1);                                     // powered up off rest
  CHECK(feed(d, {"11"}) == 0);                       // one transition only: no step
  CHECK(feed(d, {"10", "00", "01", "11"}) == +1);
}

TEST(decoder_button_debounce_500ms) {
  RotaryDecoder d;
  CHECK(d.onButton(1000) == true);
  CHECK(d.onButton(1200) == false);
  CHECK(d.onButton(1800) == true);  // 600ms after the last press
}

TEST(decoder_handles_millis_wraparound) {
  RotaryDecoder d;
  CHECK(d.onButton(0xFFFFFF00UL) == true);
  CHECK(d.onButton(0x00000010UL) == false); // 0x110 ms later
  CHECK(d.onButton(0x00000300UL) == true);
}

TEST(rotary_isr_accumulates_count_and_clicks) {
  Rotary r(12, 13, 2);
  stub::pin_level[12] = 1; stub::pin_level[13] = 1;   // at rest
  r.begin();
  const int cw[4][2] = {{1, 0}, {0, 0}, {0, 1}, {1, 1}};
  for (int n = 0; n < 2; n++)
    for (auto& l : cw) { stub::pin_level[12] = l[0]; stub::pin_level[13] = l[1]; Rotary::isrDial(); }
  CHECK(r.count() == 2);

  CHECK(r.takeClick() == false);
  stub::now_ms = 1000; Rotary::isrButton();
  stub::now_ms = 1100; Rotary::isrButton(); // bounce
  CHECK(r.takeClick() == true);
  CHECK(r.takeClick() == false);           // consumed
  CHECK(r.clickCount() == 1);
}
