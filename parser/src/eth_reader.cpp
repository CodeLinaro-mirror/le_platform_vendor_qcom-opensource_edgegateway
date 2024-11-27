/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <inttypes.h>
#include <iomanip>
#include <iostream>
#include <rte_common.h>
#include <rte_cycles.h>
#include <rte_eal.h>
#include <rte_ethdev.h>
#include <rte_mbuf.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "config.h"
#include "eth_reader.h"
#include "logger.h"

DpdkClient::DpdkClient() {
  mPortid = INVALID_PORT_ID;
  memset(mMacAddr, '0', sizeof(mMacAddr));
}

DpdkClient::~DpdkClient() { disconnect(); }

/// @brief API to check if incoming data is a Sampled value data
int DpdkClient::checkSVEtherType(uint8_t *in, size_t len) {
  if (len < MIN_PACKET_SIZE) {
    LOG_ERR("Packet is too small. Size: " << len);
    return UNKNOWN_ETHER_TYPE;
  }

  unsigned short type_offset = 12;
  if (in[12] == 0x81 && in[13] == 0x00) // with TPID
    type_offset = 16;

  // see if this is a sample value (0x88ba)
  if (in[type_offset] == 0x88 && in[type_offset + 1] == 0xba) {
    return VALID_ETHER_TYPE_SV;
  } else if (in[type_offset] == 0x88 && in[type_offset + 1] == 0xbb) {
    return VALID_ETHER_TYPE_MAGIC;
  } else if (in[type_offset] == 0x88 && in[type_offset + 1] == 0xbc) {
    return VALID_ETHER_TYPE_FAULTY;
  } else if (in[type_offset] == 0x88 && in[type_offset + 1] == 0xb8) {
    return VALID_ETHER_TYPE_GOOSE;
  } else {
    return UNKNOWN_ETHER_TYPE;
  }
  return UNKNOWN_ETHER_TYPE;
}

bool DpdkClient::connect(ICallbacksInterface *callbacks, int argc,
                         char **argv) {
  return doConnect(callbacks, argc, argv);
}

void DpdkClient::disconnect() {
  if (inReceiveThread()) {
    LOG_ERR("disconnect() can't be called from a receive thread callback");
  } else if (receiveThreadRunning()) {
    {
      std::lock_guard<std::mutex> lock(mShutdownMutex);
      mGracefulShutdown = true;
    }
    mShutdownCond.notify_all();

    // Stop the port
    rte_eth_dev_stop(mPortid);
    rte_eth_dev_close(mPortid);

    if (mIReader.joinable()) {
      LOG_INFO("Waiting for RX thread to exit");
      mIReader.join();
    }
  }
}

bool DpdkClient::isConnected() const { return mPortid; }

bool DpdkClient::sendMulticastGooseMessage(const void *data, size_t length) {
  struct rte_mbuf *mbuf = rte_pktmbuf_alloc(mbuf_pool);
  if (mbuf == NULL) {
    LOG_ERR("Error with packet allocation");
    return false;
  }
  // Prepare the Ethernet frame
  struct rte_ether_hdr *eth_hdr =
      rte_pktmbuf_mtod(mbuf, struct rte_ether_hdr *);
  rte_eth_macaddr_get(mPortid, &eth_hdr->s_addr);

  struct rte_ether_addr dst_mac = {
      .addr_bytes = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff}};
  rte_ether_addr_copy(&dst_mac, &eth_hdr->d_addr);
  // Set EtherType to 0x88b8 (GOOSE)
  eth_hdr->ether_type = rte_cpu_to_be_16(0x88b8);

  // Copy the data payload
  uint8_t *payload = (uint8_t *)(eth_hdr + 1);
  rte_memcpy(payload, data, length);

  // Set the packet length
  mbuf->pkt_len = sizeof(struct rte_ether_hdr) + length;
  mbuf->data_len = sizeof(struct rte_ether_hdr) + length;

  uint16_t nb_tx = rte_eth_tx_burst(mPortid, 0, &mbuf, 1);
  if (nb_tx < 1) {
    rte_pktmbuf_free(mbuf);
    return false;
  }
  rte_pktmbuf_free(mbuf);
  return true;
}

bool DpdkClient::doConnect(ICallbacksInterface *callbacks, int argc,
                           char **argv) {
  bool success = false;
  if (inReceiveThread()) {
    LOG_INFO("Can't attempt to connect from a receive thread callback");
  } else {
    if (receiveThreadRunning()) {
      LOG_INFO("Reconnect after an implicit disconnect");
      disconnect();
    }

    if (callbacks == nullptr) {
      LOG_ERR("Error: Callbacks cannot be null");
    } else if (tryConnect(argc, argv)) {
      LOG_INFO("Successfully Connected");
      mGracefulShutdown = false;
      mCallbacks = callbacks;
      mIReader = std::thread([this]() { receiveThread(); });

      // Rename the mIReader thread
      int rc = pthread_setname_np(mIReader.native_handle(), "parser_reader");
      if (rc != 0) {
        LOG_ERR("Error setting reader thread name");
      }
      char name[16];
      rc = pthread_getname_np(mIReader.native_handle(), &name[0], sizeof(name));
      if (rc != 0) {
        LOG_ERR("Error fetching reader thread name");
      }
      struct sched_param sched_params;
      sched_params.sched_priority = 91;
      rc = pthread_setschedparam(mIReader.native_handle(), SCHED_FIFO,
                                 &sched_params);
      if (rc != 0) {
        LOG_ERR("Error setting eth reader priority");
      }
      success = true;
      mCallbacks->onConnected();
    }
  }

  return success;
}

bool DpdkClient::inReceiveThread() const {
  return (std::this_thread::get_id() == mIReader.get_id());
}

void DpdkClient::receiveThread() {
  struct rte_mbuf *mBufs[BURST_SIZE];
  LOG_INFO("Receive thread started");

  double elapsed_time_us = (0);
  std::chrono::high_resolution_clock::time_point t_start =
      std::chrono::high_resolution_clock::now();
  std::chrono::high_resolution_clock::time_point t_end =
      std::chrono::high_resolution_clock::now();
  std::chrono::high_resolution_clock::time_point t_rdr_start =
      std::chrono::high_resolution_clock::now();
  long int counter = 0;
  std::atomic<unsigned long> goose_packet_counter;
  std::atomic_init(&goose_packet_counter, 0UL);
  pid_t rxThtid = gettid();
  bool flag = 1;
  double jd = 0;
  double diff = 0;
  double elapsed_time_ns;
  double executionTime = 0;
  bool skip = true;
  std::string out_str = "";

  while (!mGracefulShutdown && (mPortid != INVALID_PORT_ID || reconnect())) {
    while (!mGracefulShutdown) {
      t_rdr_start = std::chrono::high_resolution_clock::now();
#ifdef DEBUG
      diff = std::chrono::duration<double, std::micro>(
                 t_rdr_start - this->mReaderThreadPrevTime)
                 .count();

      jd = 1000 - diff;
      if (abs(jd) > 3000) {
        LOG_ERR("JR," << sched_getcpu() << "," << diff
                      << ", executionTime (ns): " << executionTime
                      << ", rdr slept for(ns): " << elapsed_time_ns);
      }
#endif
      const uint16_t nb_rx = rte_eth_rx_burst(mPortid, 0, mBufs, BURST_SIZE);
      LOG_DEBUG("nb_rx " << nb_rx);
      t_start = std::chrono::high_resolution_clock::now();
      if (nb_rx > 0) {
        for (uint16_t i = 0; i < nb_rx; i++) {
          uint8_t *buffer = rte_pktmbuf_mtod(mBufs[i], uint8_t *);
          uint16_t bytesReceived = rte_pktmbuf_data_len(mBufs[i]);

          if (bytesReceived < 0) {
            LOG_INFO("Exiting RX thread: " << strerror(errno));
            break;
          } else if (bytesReceived == 0) {
            if (!mGracefulShutdown) {
              LOG_INFO("Socket disconnected on remote end");
              mCallbacks->onDisconnected();
            }
            break;
          }
#ifdef DEBUG
          printPacketData(mBufs[i]);
#endif

          int type = checkSVEtherType(buffer, bytesReceived);
          if ((type == VALID_ETHER_TYPE_SV) ||
              (type == VALID_ETHER_TYPE_MAGIC) ||
              (type == VALID_ETHER_TYPE_FAULTY)) {
            t_start = std::chrono::high_resolution_clock::time_point();

            if (type == VALID_ETHER_TYPE_MAGIC) {
              t_start = std::chrono::high_resolution_clock::now();
              goose_packet_counter++;

              out_str = std::string("Reaction GOOSE Magic Payload Count=") +
                        std::to_string(goose_packet_counter);
              if (!sendMulticastGooseMessage(out_str.c_str(),
                                             out_str.length())) {
                LOG_ERR("unable to send goose packet");
              }

              t_end = std::chrono::high_resolution_clock::now();
              elapsed_time_us =
                  std::chrono::duration<double, std::micro>(t_end - t_start)
                      .count();
              if (elapsed_time_us > MAX_BYPASS_LATENCY) {
                LOG_INFO("B," << elapsed_time_us);
              }

              t_start = std::chrono::high_resolution_clock::time_point();
            } else if (type == VALID_ETHER_TYPE_FAULTY) {
              t_start = std::chrono::high_resolution_clock::now();
            }
            mCallbacks->onMessageReceived(buffer, bytesReceived, t_start);
            counter++;
          }
          rte_pktmbuf_free(mBufs[i]);
        }
      }

      executionTime =
          std::chrono::duration<double, std::nano>(
              std::chrono::high_resolution_clock::now() - t_rdr_start)
              .count();
      if (!skip) {
        this->mReaderThreadPrevTime =
            t_rdr_start +
            std::chrono::high_resolution_clock::duration((int64_t)jd);
        elapsed_time_ns = READER_THREAD_PERIOD + jd - executionTime;
      } else {
        this->mReaderThreadPrevTime = t_rdr_start;
        elapsed_time_ns = READER_THREAD_PERIOD - executionTime;
        skip = false;
      }

      struct timespec req = {
          (int)(elapsed_time_ns / 1000000000), /* secs (Must be Non-Negative) */
          (elapsed_time_ns) /* nano (Must be in range of 0 to 999999999) */
      };

      if (elapsed_time_ns > 0) {
        clock_nanosleep(CLOCK_MONOTONIC, 0, &req, NULL);
      }
    }

    mPortid = INVALID_PORT_ID;
  }

  if (!mGracefulShutdown) {
    mCallbacks->onConnectionAborted();
  }

  mCallbacks = nullptr;
  LOG_INFO("Exiting receive thread");
}

bool DpdkClient::receiveThreadRunning() const { return mIReader.joinable(); }

bool DpdkClient::reconnect() {
  constexpr auto kMinDelay = std::chrono::duration<int32_t, std::milli>(250);
  constexpr auto kMaxDelay = std::chrono::minutes(5);
  // Try reconnecting at initial delay this many times before backing off
  constexpr unsigned int kExponentialBackoffDelay =
      std::chrono::seconds(10) / kMinDelay;
  // Give up after this many tries (~2.5 hours)
  constexpr unsigned int kRetryLimit = kExponentialBackoffDelay + 40;
  auto delay = kMinDelay;
  unsigned int retryCount = 0;

  while (retryCount++ < kRetryLimit) {
    {
      std::unique_lock<std::mutex> lock(mShutdownMutex);
      mShutdownCond.wait_for(lock, delay,
                             [this]() { return mGracefulShutdown.load(); });
      if (mGracefulShutdown) {
        break;
      }
    }
    bool suppressErrorLogs = (delay == kMinDelay);
    if (!tryConnect(argc, argv, suppressErrorLogs)) {
      if (!suppressErrorLogs) {
        LOG_INFO("Failed to (re)connect, next try in %" << delay.count()
                                                        << " ms");
      }
      if (retryCount > kExponentialBackoffDelay) {
        delay *= 2;
      }
      if (delay > kMaxDelay) {
        delay = kMaxDelay;
      }
    } else {
      LOG_INFO("Successfully (re)connected");
      mCallbacks->onConnected();
      return true;
    }
  }

  return false;
}

static const struct rte_eth_conf port_conf_default = {
    .rxmode =
        {
            .offloads = DEV_RX_OFFLOAD_CHECKSUM,
        }
};

void DpdkClient::checkPortLinkStatus(uint16_t portid) {
  struct rte_eth_link link;
  rte_eth_link_get_nowait(portid, &link);
  LOG_INFO("Link status : " << link.link_status);
  if (link.link_status) {
    auto duplex_type = (link.link_duplex == ETH_LINK_FULL_DUPLEX)
                           ? "full-duplex"
                           : "half-duplex";
    LOG_INFO("Port " << portid << "Link Up - speed" << link.link_speed
                     << " Mbps - " << duplex_type);
  } else {
    LOG_INFO("Port" << portid << "Link Down");
  }
}

void DpdkClient::printPacketData(struct rte_mbuf *mbuf) {
  uint8_t *data = rte_pktmbuf_mtod(mbuf, uint8_t *);
  uint16_t len = rte_pktmbuf_data_len(mbuf);
  LOG_INFO("Packet Data Length : " << len);
  LOG_INFO_SINGLE_LINE("Packet data: ");
  for (uint16_t i = 0; i < len; i++) {
    LOG_INFO_SINGLE_LINE(std::hex << std::setw(2) << std::setfill('0')
                                  << static_cast<int>(data[i]) << " ");
  }
  LOG_INFO_SINGLE_LINE(std::dec);
}

void DpdkClient::printMacAddress(uint16_t portid) {
  struct rte_ether_addr addr;
  rte_eth_macaddr_get(portid, &addr);
  LOG_INFO("MAC address: " << std::hex << std::setw(2) << std::setfill('0')
                           << static_cast<int>(addr.addr_bytes[0]) << ":"
                           << std::hex << std::setw(2) << std::setfill('0')
                           << static_cast<int>(addr.addr_bytes[1]) << ":"
                           << std::hex << std::setw(2) << std::setfill('0')
                           << static_cast<int>(addr.addr_bytes[2]) << ":"
                           << std::hex << std::setw(2) << std::setfill('0')
                           << static_cast<int>(addr.addr_bytes[3]) << ":"
                           << std::hex << std::setw(2) << std::setfill('0')
                           << static_cast<int>(addr.addr_bytes[4]) << ":"
                           << std::hex << std::setw(2) << std::setfill('0')
                           << static_cast<int>(addr.addr_bytes[5]) << std::dec);
}

bool DpdkClient::tryConnect(int argc, char **argv, bool suppressErrorLogs) {
  errno = 0;
  struct rte_eth_link link;
  uint16_t portid = 0;
  mPortid = portid;
  this->argc = argc;
  this->argv = argv;

  // Initialize the Environment Abstraction Layer (EAL)
  int ret = rte_eal_init(argc, argv);
  if (ret < 0)
    rte_exit(EXIT_FAILURE, "Error with EAL initialization\n");

  int nb_ports = rte_eth_dev_count_avail();
  LOG_INFO("Number of ports available: " << nb_ports);

  // Check that there is at least one port available
  if (rte_eth_dev_count_avail() == 0)
    rte_exit(EXIT_FAILURE, "No Ethernet ports - bye\n");

  // Create a new mempool to hold the mbufs
  mbuf_pool = rte_pktmbuf_pool_create(
      "MBUF_POOL", NUM_MBUFS * rte_eth_dev_count_avail(), MBUF_CACHE_SIZE, 0,
      RTE_MBUF_DEFAULT_BUF_SIZE, rte_socket_id());
  if (mbuf_pool == NULL)
    rte_exit(EXIT_FAILURE, "Cannot create mbuf pool\n");

  // Initialize the port
  struct rte_eth_conf port_conf = port_conf_default;
  ret = rte_eth_dev_configure(portid, 1, 1, &port_conf);
  if (ret < 0)
    rte_exit(EXIT_FAILURE, "Cannot configure device: err=%d, port=%u\n", ret,
             portid);

  // Allocate and set up RX queue
  ret = rte_eth_rx_queue_setup(portid, 0, RX_RING_SIZE,
                               rte_eth_dev_socket_id(portid), NULL, mbuf_pool);
  if (ret < 0)
    rte_exit(EXIT_FAILURE, "rte_eth_rx_queue_setup:err=%d, port=%u\n", ret,
             portid);

  // Allocate and set up TX queue
  ret = rte_eth_tx_queue_setup(portid, 0, TX_RING_SIZE,
                               rte_eth_dev_socket_id(portid), NULL);
  if (ret < 0)
    rte_exit(EXIT_FAILURE, "rte_eth_tx_queue_setup:err=%d, port=%u\n", ret,
             portid);

  // Start the Ethernet port
  ret = rte_eth_dev_start(portid);
  if (ret < 0)
    rte_exit(EXIT_FAILURE, "rte_eth_dev_start:err=%d, port=%u\n", ret, portid);

  // Display the port MAC address
  printMacAddress(portid);
  rte_eth_link_get_nowait(portid, &link);
  rte_delay_us_sleep(5 * RTE_DURATION_SEC);

  while (link.link_status != 1) {
    rte_eth_link_get_nowait(portid, &link);
    LOG_INFO("Port" << portid << "Link Down\n Retrying after 1000000 us");
    rte_delay_us_sleep(RTE_DURATION_SEC);
  }
  checkPortLinkStatus(portid);
  printMacAddress(portid);

  return true;
}