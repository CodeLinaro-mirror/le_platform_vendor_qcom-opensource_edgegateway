/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <cmath>
#include <complex>
#include <iostream>
#include <vector>

#include "fft.h"

#define PI 3.14159265358979323846
#define COUNT 4000

void stress_cpu_fft(void) {
  const int N = COUNT;
  std::vector<std::complex<double>> data(N);
  for (int i = 0; i < N; ++i) {
    data[i] = std::complex<double>(sin(2 * PI * i / N), 0);
  }

  fft(data);
}

// Function to perform the FFT
void fft(std::vector<std::complex<double>> &a) {
  int n = a.size();
  if (n <= 1)
    return;

  // Divide
  std::vector<std::complex<double>> even(n / 2);
  std::vector<std::complex<double>> odd(n / 2);
  for (int i = 0; i < n / 2; ++i) {
    even[i] = a[i * 2];
    odd[i] = a[i * 2 + 1];
  }

  // Conquer
  fft(even);
  fft(odd);

  // Combine
  for (int i = 0; i < n / 2; ++i) {
    std::complex<double> t = std::polar(1.0, -2 * PI * i / n) * odd[i];
    a[i] = even[i] + t;
    a[i + n / 2] = even[i] - t;
  }
}
