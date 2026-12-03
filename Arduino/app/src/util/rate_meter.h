#pragma once
#ifndef _UTIL_RATE_METER_H_
#define _UTIL_RATE_METER_H_

// Measured frame rate over a moving window: the start times of the last N
// frames, rate = (frames - 1) / (newest - oldest). Pure C++ (host tests).
template <int N>
class RateMeter {
public:
  void tick(unsigned long now_us) {
    t_[next_] = now_us;
    next_ = (next_ + 1) % N;
    if (n_ < N) n_++;
  }
  // [Hz]; 0 until two frames
  float hz() const {
    if (n_ < 2) return 0.0f;
    const int newest = (next_ + N - 1) % N;
    const int oldest = n_ < N ? 0 : next_;
    const unsigned long span = t_[newest] - t_[oldest];   // wraps correctly
    return span ? (float)((n_ - 1) * 1000000.0 / (double)span) : 0.0f;
  }
private:
  unsigned long t_[N] = {};
  int n_ = 0, next_ = 0;
};

#endif // _UTIL_RATE_METER_H_
