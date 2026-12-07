// A fixed, deterministic in-memory training set shared by harnesses that fuzz something other than data.
#pragma once
#include <cmath>
#include <vector>

struct TinyData {
  static const int kRows = 64;
  static const int kCols = 4;
  std::vector<double> x;
  std::vector<float> y;
  TinyData() : x(kRows * kCols), y(kRows) {
    for (int r = 0; r < kRows; ++r) {
      for (int c = 0; c < kCols; ++c) x[r * kCols + c] = static_cast<double>((r * (c + 3) + c * 7) % 17) - 4.0;
      y[r] = static_cast<float>((x[r * kCols] + 2.0 * x[r * kCols + 1] > 3.0) ? 1 : 0);
    }
  }
};
