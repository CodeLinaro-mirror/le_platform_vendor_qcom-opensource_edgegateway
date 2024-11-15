/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef DECODER_H
#define DECODER_H

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <iostream>
#include <mutex>
#include <queue>
#include <thread>
#include <unordered_map>
#include <vector>

#include "config.h"
#include "mqtt_metadata.h"
#include "stream.h"

#define TAG_SAVPDU 0x60
#define TAG_NUM_ASDU 0x80
#define TAG_SEQ_ASDU 0xA2
#define TAG_ASDU 0x30
#define TAG_ASDU_SVID 0x80
#define TAG_ASDU_SMPCNT 0x82
#define TAG_ASDU_CONFREV 0x83
#define TAG_ASDU_SMPSYNCH 0x85
#define TAG_ASDU_PHSMEAS1 0x87

#define MAX_QUEUE_SIZE 42
#define MAX_NUM_QUEUE 10

typedef struct {
  uint8_t *data;
  size_t len;
  std::chrono::high_resolution_clock::time_point t;
} buffer;

typedef struct decoderOut {
  bool drop;
  int appID;
  int length;
  asdu *asdus[MAX_PHASE_MEASUREMENT_LENGTH];
  uint8_t asdu_len;
} decoderOut;

class Decoder {
private:
  std::queue<buffer *> mEthernetQueue[MAX_NUM_QUEUE];
  int mCurrQIdxEnq;
  int mCurrQIdxDeq;
  std::condition_variable mEnqueueCond;
  std::condition_variable mDequeueCond;
  std::mutex mQueueMtx[MAX_NUM_QUEUE];
  std::atomic<bool> mEnqueued;
  std::atomic<bool> mDequeued;
  bool mIsReaderWaiting;
  std::atomic<bool> mAlive;
  std::thread mIDecoder;
  MQTTMetadata *mMetadataConfig;
  strm *mStream;

  void executeThread();

public:
  Decoder();
  ~Decoder();
  void beginDecoder();
  void decode(buffer *buf, decoderOut &out);
  int checkSVEtherType(uint8_t *buf, size_t len);
  int getLengthFromTLV(uint8_t *buf, int &bufIndex);
  void getAsduInfo(uint8_t *in, int index, int32_t *out);
  void
  enqueueEthernetData(uint8_t *data, size_t length,
                      std::chrono::high_resolution_clock::time_point timestamp);
};

#endif /* DECODER_H */