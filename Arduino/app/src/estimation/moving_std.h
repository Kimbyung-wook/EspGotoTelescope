#pragma once
#ifndef _MOVING_STD_H_
#define _MOVING_STD_H_
#include <math.h>

// Standard deviation of the last N samples (moving window). The window mean is
// subtracted before summing, so a large constant angle does not cost precision.
// Pure C++: host tests use it as-is.
template <int N>
class MovingStd {
public:
  void reset() { n_ = 0; next_ = 0; }
  void add(float v) {
    buf_[next_] = v;
    next_ = (next_ + 1) % N;
    if (n_ < N) n_++;
  }
  int count() const { return n_; }
  float mean() const {
    double s = 0.0;
    for (int i = 0; i < n_; i++) s += buf_[i];
    return n_ ? (float)(s / n_) : 0.0f;
  }
  // Sample standard deviation (n - 1); 0 below two samples
  float stddev() const {
    if (n_ < 2) return 0.0f;
    const double m = mean();
    double ss = 0.0;
    for (int i = 0; i < n_; i++) { const double d = buf_[i] - m; ss += d * d; }
    return (float)sqrt(ss / (n_ - 1));
  }
private:
  float buf_[N] = {};
  int n_ = 0, next_ = 0;
};

#endif // _MOVING_STD_H_
