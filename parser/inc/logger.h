/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef LOGGER_H
#define LOGGER_H

#include <iomanip>
#include <iostream>
#include <sys/syscall.h>
#include <unistd.h>

#define gettid() syscall(SYS_gettid)

// Define the debug print macro
#ifdef DEBUG
#define LOG_DEBUG(msg) std::cerr << "DEBUG: " << msg << std::endl
#define LOG_TRACE(msg)                                                         \
  std::cout << "TRACE: " << "[" << __FILE__ << "] " << "[" << __func__ << "] " \
            << "[" << __LINE__ << "] " << msg << std::endl
#else
#define LOG_DEBUG(msg)
#define LOG_TRACE(msg)
#endif

#define LOG_INFO_SINGLE_LINE(msg) std::cout << msg
#define LOG_INFO(msg) std::cout << "INFO: " << msg << std::endl
#define LOG_ERR(msg) std::cerr << "ERROR: " << msg << std::endl
#define LOG_ERR_LONG(msg)                                                      \
  std::cerr << "ERROR: " << "[" << __FILE__ << "] " << "[" << __func__ << "] " \
            << "[" << __LINE__ << "] " << msg << std::endl

#endif /* LOGGER_H */