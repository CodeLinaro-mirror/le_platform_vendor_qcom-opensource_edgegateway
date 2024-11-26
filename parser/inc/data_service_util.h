/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef DATA_SERVICE_UTIL_H
#define DATA_SERVICE_UTIL_H

#include <string>

#define TCP_SERVER_IP "192.168.122.2"
#define TCP_MAX_RETRY 3
#define TCP_SEND_SUCCESS 0
#define TCP_FAILED (-1)
#define PORT 49152

class DataSrvClient {
public:
  DataSrvClient() : mSocketFd(-1) { mSocketInitStatus = false; }
  int tcp_soc_send_data(const char *buf, size_t bufferLength, std::string stmId);

private:
  bool mSocketInitStatus;
  int mSocketFd;
};

#endif /* DATA_SERVICE_UTIL_H */