/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <chrono>
#include <pthread.h>
#include <unistd.h>

#include "logger.h"
#include "sv_parser.h"

int main(int argc, char *argv[]) {
  LOG_INFO("Parser initing");

  // Rename the Main thread
  int rc = pthread_setname_np(pthread_self(), "parser_main");

  auto t_start = std::chrono::high_resolution_clock::now();
  SvParser *parser = new SvParser(argc, argv);
  double elapsed_time_ms = (0);

  while (1) {
    sleep(1000);
  }

  return 0;
}
