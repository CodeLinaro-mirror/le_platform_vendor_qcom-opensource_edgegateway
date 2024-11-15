/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef ETH_READER_H
#define ETH_READER_H

#include "config.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#define INVALID_PORT_ID (-1)

// DPDK
#define RX_RING_SIZE 128
#define TX_RING_SIZE 128
#define NUM_MBUFS 8191
#define MBUF_CACHE_SIZE 250
#define BURST_SIZE 128

#define RTE_DURATION_SEC 1000000
#define MAX_BYPASS_LATENCY 500
#define READER_THREAD_PERIOD 1000000.00

class DpdkClient {
public:
  DpdkClient();

  ~DpdkClient();

  // Interface for sending callbacks from Reader thread
  class ICallbacksInterface {
  public:
    /**
     * Invoked from within the context of the read thread when a message is
     * received.
     *
     * @param data Buffer containing received message data
     * @param length Size of the message in bytes
     */
    virtual void onMessageReceived(
        uint8_t *data, size_t length,
        std::chrono::high_resolution_clock::time_point timestamp) = 0;

    /**
     * Called when the connection is successfully (re-)established.
     */
    virtual void onConnected() {};

    /**
     * Called when we have failed to (re-)establish the conn. after many
     * attempts and are giving up.
     */
    virtual void onConnectionAborted() {};

    /**
     * Invoked when the conn. is destroyed, and this connection loss was not
     * the result of an explicit call to disconnect(), i.e. the connection was
     * terminated on the remote end.
     */
    virtual void onDisconnected() {};
  };

  /**
   * Synchronously attempts to establish the connection.
   * If this connection attempt is successful, starts a receive
   * thread to handle incoming data, and uses this
   * thread to automatically reconnect if disconnected by the remote end.
   *
   * @param callbacks
   *
   * @return true if the connection was successful
   */
  bool connect(ICallbacksInterface *callbacks, int argc, char **argv);

  /**
   * Performs graceful teardown of the connection. After this function returns,
   * this object will no longer invoke any callbacks or hold a reference to the
   * callbacks object provided to connect().
   */
  void disconnect();

  /**
   * @return true if the conn. is proper
   */
  bool isConnected() const;

  /**
   * Send a message over the ethernet. Safe to call from any thread.
   *
   * @param data Buffer containing message data
   * @param length Size of the message to send in bytes
   *
   * @return true if the message was successfully sent
   */
  bool sendMessage(const void *data, size_t length);
  bool sendMulticastGooseMessage(const void *data, size_t length);

private:
  uint16_t mPortid;
  char mMacAddr[MAX_ETH_ADDR_LEN];
  ICallbacksInterface *mCallbacks;
  struct rte_mempool *mbuf_pool;

  // cmd line args
  int argc;
  char **argv;

  // Thread to continously recieve data from Ethernet conn.
  std::thread mIReader;
  std::atomic<bool> mGracefulShutdown;

  //! Condition variable used as the method to wake the RX thread when we want
  //! to disconnect, but it's trying to reconnect automatically
  std::condition_variable mShutdownCond;
  std::mutex mShutdownMutex;

  std::chrono::high_resolution_clock::time_point mReaderThreadPrevTime;

  int checkSVEtherType(uint8_t *in, size_t len);
  void checkPortLinkStatus(uint16_t portid);
  bool doConnect(ICallbacksInterface *callbacks, int argc, char **argv);
  bool inReceiveThread() const;
  void printPacketData(struct rte_mbuf *mbuf);
  void printMacAddress(uint16_t portid);
  void receiveThread();
  bool receiveThreadRunning() const;
  bool reconnect();
  bool tryConnect(int argc, char **argv, bool suppressErrorLogs = false);
  std::string stringToHex(const std::string &input);
};

#endif /* ETH_READER_H */