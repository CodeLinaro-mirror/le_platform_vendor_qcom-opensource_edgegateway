/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef FFT_H
#define FFT_H

#include <complex>
#include <vector>

void stress_cpu_fft(void);
void fft(std::vector<std::complex<double>> &a);

#endif /* FFT_H */
