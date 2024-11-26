/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef STREAM_H
#define STREAM_H

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <queue>
#include <signal.h>
#include <string>
#include <thread>
#include <time.h>

#include "data_service_util.h"
#include "fft.h"
#include "json_util.h"
#include "logger.h"
#include "power.h"
#include "pub_sub.h"

#define MQTT_SLEEP_DURATION 2500
#define STRM_DATA_TYPE_ASDU 1
#define STATE_ACTIVE 1
#define STATE_INACTIVE 0
#define HRT_DURATION 12000
#define SKIP_DURATION 38000
#define MAX_PACKET_LATENCY 7000
#define PROTECTION_THREAD_PERIOD 5000000
#define PROTECTION_THREAD_PERIOD_MS 5000
#define PROTECTION_THREAD_MAX_JITTER 50
#define VOLTAGE_THRESHOLD 3000

typedef struct streamData {
  uint8_t dataType;
  uint8_t dataLen;
  uint8_t *data;
} streamData;

typedef enum fftExecState {
  FFT_EXEC_STATE_NOT_STARTED = 0,
  FFT_EXEC_STATE_STARTED
} fftExecState;

class strm {
private:
  /**
   * Local callback & listener class for use with the client connection.
   * This is primarily intended to receive messages, but it will also monitor
   * the connection to the broker. If the connection is lost, it will attempt
   * to restore the connection and re-subscribe to the topic.
   */
  class StreamCallback : public virtual mqtt::callback,
                         public virtual mqtt::iaction_listener {
    // Counter for the number of connection retries
    int mRetry;
    // The MQTT client
    mqtt::async_client &mClient;
    // Options to use if we need to reconnect
    mqtt::connect_options mConnectionOptions;
    JsonUtil mJsonUtil;
    /*
     * An action listener to display the result of actions.
     * This deomonstrates manually reconnecting to the broker by calling
     * connect() again. This is a possibility for an application that keeps
     * a copy of it's original connect_options, or if the app wants to
     * reconnect with different options.
     * Another way this can be done manually, if using the same options, is
     * to just call the async_client::reconnect() method.
     */

    void reconnect() {
      std::this_thread::sleep_for(
          std::chrono::milliseconds(MQTT_SLEEP_DURATION));
      try {
        mClient.connect(mConnectionOptions, nullptr, *this);
      } catch (const mqtt::exception &exc) {
        LOG_ERR(exc.what());
        exit(1);
      }
    }

    // Re-connection failure
    void on_failure(const mqtt::token &tok) override {
      std::this_thread::sleep_for(
          std::chrono::milliseconds(MQTT_SLEEP_DURATION));
      LOG_ERR_LONG("Connection attempt failed");
      if (++mRetry > N_RETRY_ATTEMPTS) {
        delete this;
      } else {
        reconnect();
      }
    }

    /* (Re)connection success
     * Either this or connected() can be used for callbacks.
     */
    void on_success(const mqtt::token &tok) override {}

    // (Re)connection success
    void connected(const std::string &cause) override {
      mClient.subscribe(EVENT_TOPIC_STREAM_METADATA, QOS, nullptr,
                        mSubListener);
    }

    /* Callback for when the connection is lost.
     * This will initiate the attempt to manually reconnect.
     */
    void connection_lost(const std::string &cause) override {
      std::this_thread::sleep_for(
          std::chrono::milliseconds(MQTT_SLEEP_DURATION));
      LOG_INFO("Connection lost");
      if (!cause.empty()) {
        LOG_ERR("\tcause: " << cause);
      }
      LOG_INFO("Reconnecting...");
      mRetry = 0;
      reconnect();
    }

    // Callback for when a message arrives.
    void message_arrived(mqtt::const_message_ptr msg) override {
      LOG_INFO("Stream Message arrived");
      LOG_INFO("\ttopic: '" << msg->get_topic() << "'");
      LOG_INFO("\tpayload: '" << msg->to_string() << "'");

      streamMetaData stm;
      mJsonUtil.parseJSON(msg->to_string().c_str(), stm);
      if (stm.streamId == mStream->mStreamId) {
        mPowerAnalysis->PowerConfig(stm);
        mStream->mSamplingRate = stm.samplesPerPeriod;
        mStream->mSampleCountOfLastAsduInCsv =
            (mStream->mFreqHz * mStream->getSamplingRate()) -
            (mStream->mNumWavesDb * mStream->getSamplingRate()) - 1;
        mStream->mSampleCountOfLastAsduInDb =
            (mStream->mFreqHz * mStream->mSamplingRate) - 1;
      }
    }

    void delivery_complete(mqtt::delivery_token_ptr token) override {}

  public:
    ActionListener mSubListener;
    PowerAnalysis *mPowerAnalysis;
    strm *mStream;
    StreamCallback(strm *aStrm, mqtt::async_client &cli,
                   mqtt::connect_options &connOpts, PowerAnalysis *power)
        : mStream(aStrm), mRetry(0), mClient(cli), mConnectionOptions(connOpts),
          mSubListener("Subscription"), mPowerAnalysis(power) {}
  };

  std::thread mStreamThread;
  std::thread mStreamProtectionThread;
  std::queue<streamData> mStreamDataQueue;
  std::mutex mQueueMtx;
  std::condition_variable mQueueCond;
  int mStreamState;
  JsonUtil mJsonUtil;
  PubSub mPubSubClient;
  DataSrvClient mDataSrvClient;
  int mSockFd;
  char mMacAddr[MAX_ETH_ADDR_LEN];
  uint16_t mFreqHz;
  uint16_t mNumWavesDb;
  uint16_t mPrevSampleCount;
  uint16_t mPrevAsduVoltage;
  bool mWroteToCsv;
  bool mWroteToDb;
  uint16_t mSampleCountOfLastAsduInCsv;
  uint16_t mSampleCountOfLastAsduInDb;
  std::atomic<bool> mFftExecState;
  size_t mNumPktsDrop;
  uint16_t mSamplingRate;
  std::string mStreamId;
  StreamCallback *mCallback;

  static void *strmThrdRoutine(void *param);
  static void *protectionFuncThrdRoutine(void *param);

  PowerAnalysis mPowerAnalysis;
  bool mAvoidDiffCheck;
  std::chrono::high_resolution_clock::time_point mSkipTimestamp;

public:
  strm(std::string streamId, int state, uint16_t samplingRate,
       streamMetaData strmMetaData);
  void prcsStrmData(void);
  int enqStrmData(streamData data);
  int deqStrmData(streamData &data);
  void setStrmState(int state);
  int getStrmState(void);
  std::queue<threePhase> mGooseAlarmsQueue;
  std::mutex mGooseAlarmsQueueMtx;
  std::chrono::high_resolution_clock::time_point mPrevTime;
  uint16_t getSamplingRate() { return mSamplingRate; }
  std::string getStreamID() { return mStreamId; }
};

#endif /* STREAM_H */
