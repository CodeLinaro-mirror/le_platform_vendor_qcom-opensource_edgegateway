/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <cstddef>
#include <cstring>
#include <pthread.h>
#include <unistd.h>

#include "config.h"
#include "decoder.h"
#include "logger.h"
#include "sv_parser.h"

Decoder::Decoder() {
  mEnqueued = false;
  mIsReaderWaiting = false;

  mCurrQIdxEnq = 0;
  mCurrQIdxDeq = 0;
  mStream = NULL;
  mMetadataConfig = MQTTMetadata::getInstance();
}

Decoder::~Decoder() {}

void Decoder::beginDecoder() {
  mAlive = true;
  mIDecoder = std::thread([this]() { executeThread(); });
  // Rename the mIReader thread
  int rc = pthread_setname_np(mIDecoder.native_handle(), "parser_decoder");
  if (rc != 0) {
    LOG_ERR("Error setting decoder thread name");
  }
  char name[16];
  rc = pthread_getname_np(mIDecoder.native_handle(), &name[0], sizeof(name));
  if (rc != 0) {
    LOG_ERR("Error fetching decoder thread name");
  }
  LOG_INFO("Decoder thread name: " << name);

  mIDecoder.detach();
}

void Decoder::decode(buffer *buf, decoderOut &out) {
  uint8_t *in = buf->data;
  if (!in) {
    LOG_ERR("Invalid Data");
    return;
  }

  std::chrono::steady_clock::time_point begin =
      std::chrono::steady_clock::now();
  int cursor = checkSVEtherType(buf->data, buf->len);
  if (cursor > 0) {
    out.appID = in[cursor] << 8 | in[cursor + 1];
    cursor = cursor + 2;
    out.length = in[cursor] << 8 | in[cursor + 1];
    cursor = cursor + 2;

    cursor = cursor + 2;
    cursor = cursor + 2;

    if (in[cursor] != TAG_SAVPDU) {
      return;
    }
    getLengthFromTLV(in, cursor);
    int numASDU = 0;
    if (in[cursor] == TAG_NUM_ASDU) {
      cursor = cursor + 2;
      numASDU = in[cursor];
    }

    cursor = cursor + 1;
    if (in[cursor] == TAG_SEQ_ASDU)
      getLengthFromTLV(in, cursor);

    int len;
    asdu *asduData = new asdu;
    asduData->t = buf->t;
    out.asdu_len = numASDU;
    for (int i = 0; i < numASDU; i++) {
      memset(asduData->phaseMeasurement, -1,
             sizeof(asduData->phaseMeasurement));
      if (in[cursor] == TAG_ASDU) {
        int ret = getLengthFromTLV(in, cursor);
      }
      if (in[cursor] == TAG_ASDU_SVID) {
        len = getLengthFromTLV(in, cursor);
        memset(asduData->svId, '\0', sizeof(asduData->svId));
        for (int i = 0; i < len; i++) {
          asduData->svId[i] = in[cursor + i];
        }
        asduData->svIdLength = len;
        cursor = cursor + len;
      }
      if (in[cursor] == TAG_ASDU_SMPCNT) {
        cursor = cursor + 2;
        asduData->smpCnt = in[cursor] << 8 | in[cursor + 1];
      }
      cursor = cursor + 2;
      if (in[cursor] == TAG_ASDU_CONFREV) {
        cursor = cursor + 4;
      }
      cursor = cursor + 2;
      if (in[cursor] == TAG_ASDU_SMPSYNCH) {
        cursor = cursor + 2;
      }
      cursor = cursor + 1;
      if (in[cursor] == TAG_ASDU_PHSMEAS1) {
        cursor = cursor + 2;
        getAsduInfo(in, cursor, asduData->phaseMeasurement);
        cursor = cursor + 64;
      }
      out.asdus[i] = asduData;
    }
    out.drop = false;
  }
  out.drop = true;
}

void Decoder::getAsduInfo(uint8_t *in, int index, int32_t *out) {
  for (int i = 0; i < 64; i = i + 8) {
    out[i / 8] = in[i + index] << 24 | in[i + index + 1] << 16 |
                 in[i + index + 2] << 8 | in[i + index + 3];
  }
}

// returns actual payload cursor i.e after 88ba
int Decoder::checkSVEtherType(uint8_t *in, size_t len) {
  if (len < MIN_PACKET_SIZE) {
    LOG_ERR("packet is too small. Size: " << len);
    return INVALID;
  }

  unsigned short type_offset = 12;
  if (in[12] == 0x81 && in[13] == 0x00)
    type_offset = 16;

  if (in[type_offset] == 0x88 &&
      (in[type_offset + 1] == 0xba || in[type_offset + 1] == 0xbb ||
       in[type_offset + 1] == 0xbc)) {
    return type_offset + 2;
  }
  return INVALID;
}

int Decoder::getLengthFromTLV(uint8_t *in, int &bufIndex) {
  // If the first length octet < 0x80, that is the length.
  int idx = ++bufIndex;
  if (in[idx] < 0x80) {
    bufIndex++;
    return in[idx];
  } else {
    // If the first length octet is 0x8x, then the length is the next x octets.
    int length_len = 0x7F & in[idx];
    int len = 0;
    for (int i = 1; i <= length_len; i++) {
      len << 8;
      len |= in[i + idx];
      ++bufIndex;
    }
    bufIndex++;
    return len;
  }
  return -1;
}

void Decoder::enqueueEthernetData(
    uint8_t *data, size_t length,
    std::chrono::high_resolution_clock::time_point timestamp) {

  mQueueMtx[mCurrQIdxEnq].lock();
  int tempQIdx = mCurrQIdxEnq;
  while (mEthernetQueue[mCurrQIdxEnq].size() >= MAX_QUEUE_SIZE) {
    LOG_TRACE("executeThread(): Waiting to dequeue");
    mQueueMtx[mCurrQIdxEnq].unlock();
    mCurrQIdxEnq++;
    if (mCurrQIdxEnq == MAX_NUM_QUEUE) {
      mCurrQIdxEnq = mCurrQIdxEnq % MAX_NUM_QUEUE;
    }
    LOG_TRACE("ethQ idx " << mCurrQIdxEnq
                          << "  size: " << mEthernetQueue[mCurrQIdxEnq].size());
    mQueueMtx[mCurrQIdxEnq].lock();
  }
  buffer *buf = new buffer;
  buf->data = new uint8_t[length + 1];
  if (!buf->data) {
    LOG_ERR_LONG("Memory not allocated");
    return;
  }
  buf->len = length;
  buf->t = timestamp;
  memcpy(buf->data, data, length);

  mEthernetQueue[mCurrQIdxEnq].push(buf);
  mEnqueued = true;

  mQueueMtx[mCurrQIdxEnq].unlock();

  mEnqueueCond.notify_all();
}

void Decoder::executeThread() {
  buffer *ethData;
  ethData = NULL;
  std::string streamId;
  auto t_start = std::chrono::high_resolution_clock::now();
  auto t_end = std::chrono::high_resolution_clock::now();
  double elapsed_time_ms = (0);
  std::chrono::high_resolution_clock::time_point start =
      std::chrono::high_resolution_clock::now();
  int elapsed_time_us = -1;
  streamMetaData mqttConfig;
  while (mAlive) {
    decoderOut out;

    mQueueMtx[mCurrQIdxDeq].lock();
    while (mEthernetQueue[mCurrQIdxDeq].empty()) {
      mQueueMtx[mCurrQIdxDeq].unlock();
      mCurrQIdxDeq++;
      if (mCurrQIdxDeq == MAX_NUM_QUEUE) {
        mCurrQIdxDeq = mCurrQIdxDeq % MAX_NUM_QUEUE;
      }
      mQueueMtx[mCurrQIdxDeq].lock();
    }

    if (!mEthernetQueue[mCurrQIdxDeq].empty()) {
      start = std::chrono::high_resolution_clock::now();
      ethData = mEthernetQueue[mCurrQIdxDeq].front();
      mEthernetQueue[mCurrQIdxDeq].pop();
      mQueueMtx[mCurrQIdxDeq].unlock();

      decode(ethData, out);

      for (auto asdu_index = 0; asdu_index < out.asdu_len; asdu_index++) {
        streamId = std::string(out.asdus[asdu_index]->svId);
        mMetadataConfig->getConfig(streamId, mqttConfig);
        if (mqttConfig.startMergingUnit) {
          if (mStream == NULL) {
            streamMetaData streamConfig;
            mMetadataConfig->getConfig(streamId, streamConfig);
            mStream = new strm(streamId, STATE_ACTIVE,
                               streamConfig.samplesPerPeriod, streamConfig);
          }
          streamData spd;
          spd.dataType = STRM_DATA_TYPE_ASDU;
          spd.dataLen = sizeof(asdu);
          try {
            spd.data = (uint8_t *)(out.asdus[asdu_index]);
          } catch (const std::bad_alloc &ba) {
            LOG_ERR_LONG("bad_alloc caught: " << ba.what());
            break;
          }
          mStream->enqStrmData(spd);
        } else {
          delete out.asdus[asdu_index];
        }
      }

#ifdef DEBUG
      elapsed_time_us = std::chrono::duration<double, std::micro>(
                            std::chrono::high_resolution_clock::now() - start)
                            .count();
      if (elapsed_time_us > 50) {
        LOG_ERR("Decode & Enqueue: " << elapsed_time_us);
      }
#endif

      delete[] ethData->data;
      ethData->data = NULL;
      delete ethData;
      ethData = NULL;
    } else {
      mQueueMtx[mCurrQIdxDeq].unlock();
    }

    #ifdef DEBUG
    LOG_DEBUG("Printing Decoded info, thread: " << std::this_thread::get_id());
    LOG_DEBUG("AppID:" << out.appID);
    LOG_DEBUG("drop:" << out.drop);
    LOG_DEBUG("Length:" << out.length);
    for (auto asdu_index = 0; asdu_index < out.asdu_len; asdu_index++) {
      LOG_DEBUG("Asdus.Svid:" << out.asdus[asdu_index]->svId);
      LOG_DEBUG("Asdus.svIdLength:" << out.asdus[asdu_index]->svIdLength);
      LOG_DEBUG("Asdus.Smpcnt:" << out.asdus[asdu_index]->smpCnt);
      for (auto j : out.asdus[asdu_index]->phaseMeasurement) {
        LOG_DEBUG("Asdus.phaseMeasurement:" << j);
      }
    }
    #endif
  }
}
