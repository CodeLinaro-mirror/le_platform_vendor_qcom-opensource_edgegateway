/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "data_service_util.h"
#include "logger.h"
#include "config.h"

int DataSrvClient::tcp_soc_send_data(const char *buf, size_t bufferLength,
                                     std::string strmId) {
  struct sockaddr_in servaddr, cli;
  if (!mSocketInitStatus) {
    mSocketFd = socket(AF_INET, SOCK_STREAM, 0);
    if (mSocketFd == INVALID) {
      LOG_ERR("TCP_socket_create_failed");
      return TCP_FAILED;
    }
    bzero(&servaddr, sizeof(servaddr));
    servaddr.sin_family = AF_INET;
    servaddr.sin_addr.s_addr = inet_addr(TCP_SERVER_IP);
    servaddr.sin_port = htons(PORT);

    for (int i = 0; i < TCP_MAX_RETRY; i++) {
      if (connect(mSocketFd, (struct sockaddr *)&servaddr, sizeof(servaddr)) ==
          -1) {
        LOG_ERR("TCP_connect_failed ");
        if (i == TCP_MAX_RETRY) {
          return TCP_FAILED;
        }
      } else {
        LOG_INFO("Socket creation successful");
        break;
      }

      sleep(1);
    }
    mSocketInitStatus = true;
  }

  int ret_val = 0;
  while ((bufferLength != 0) &&
         ((ret_val = write(mSocketFd, buf, bufferLength)) != 0)) {
    if (-1 == ret_val) {
      if ((EAGAIN == errno) || (EBUSY == errno)) {
        continue;
      } else {
        LOG_ERR("TCP_write_failed");
        perror("Error: ");
        mSocketInitStatus = false;
        return TCP_FAILED;
      }
    }
    LOG_DEBUG(__func__ << " bufferLength: " << bufferLength);

    bufferLength -= ret_val;
    buf += ret_val;
  }

  LOG_TRACE(
      "Socket success: "
      << strmId << ",t: "
      << std::chrono::high_resolution_clock::now().time_since_epoch().count());
  return TCP_SEND_SUCCESS;
}
