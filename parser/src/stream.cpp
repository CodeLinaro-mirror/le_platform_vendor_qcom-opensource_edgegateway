/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <arpa/inet.h>
#include <assert.h>
#include <chrono>
#include <inttypes.h>
#include <iostream>
#include <net/ethernet.h>
#include <net/if.h>
#include <netpacket/packet.h>
#include <pthread.h>
#include <ratio>
#include <string>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include "config.h"
#include "data_service_util.h"
#include "fft.h"
#include "json_util.h"
#include "logger.h"
#include "stream.h"

void *strm::protectionFuncThrdRoutine(void *param) {
  strm *stream = (strm *)param;
  std::atomic<unsigned long> goose_packet_counter;
  std::atomic_init(&goose_packet_counter, 0UL);
  pid_t rxThtid = gettid();
  double count = 0;
  static int trace_count = 0;
  int hrt_counter = 0;
  LOG_INFO("Starting Protection Thread");

  if (nullptr != stream) {
    while (1) {
      hrt_counter++;
      if (hrt_counter > HRT_DURATION) {
        LOG_INFO("HR," << stream->mStreamId);
        hrt_counter = 0;
      }
      std::chrono::high_resolution_clock::time_point curnt_time =
          std::chrono::high_resolution_clock::now();
      auto jp = std::chrono::duration<double, std::micro>(curnt_time -
                                                          stream->mPrevTime)
                    .count();
      if (abs(PROTECTION_THREAD_PERIOD_MS - jp) > PROTECTION_THREAD_MAX_JITTER) {
        LOG_ERR("J," << stream->mStreamId << "," << jp);
      }

      stream->mPrevTime = curnt_time;

      if (stream->mFftExecState == FFT_EXEC_STATE_NOT_STARTED) {
        stream->mFftExecState = (!stream->mFftExecState);
        std::chrono::high_resolution_clock::time_point start =
            std::chrono::high_resolution_clock::now();
        stress_cpu_fft();
        stream->mFftExecState = (!stream->mFftExecState);

        int elapsed_time_us =
            std::chrono::duration<double, std::micro>(
                std::chrono::high_resolution_clock::now() - start)
                .count();

        LOG_TRACE("Fft execution time ," << elapsed_time_us);
      } else {
        LOG_INFO("NOT_EXECUTED_FFT stream_id : " << stream->mStreamId);
      }

      stream->mGooseAlarmsQueueMtx.lock();
      if (!stream->mGooseAlarmsQueue.empty()) {
        for (int i = 0; i < stream->mGooseAlarmsQueue.size(); i++) {
          threePhase sendData;
          sendData = stream->mGooseAlarmsQueue.front();
          stream->mGooseAlarmsQueue.pop();
          stream->mGooseAlarmsQueueMtx.unlock();

          goose_packet_counter++;

          count = std::chrono::duration<double, std::micro>(
                      std::chrono::high_resolution_clock::now() - sendData.t)
                      .count();
          if (count > MAX_PACKET_LATENCY) {
            LOG_INFO("F," << std::to_string(count));
          }

          if (!stream->mAvoidDiffCheck) {
            if (std::chrono::duration<double, std::milli>(
                    std::chrono::high_resolution_clock::now() -
                    stream->mSkipTimestamp)
                    .count() < SKIP_DURATION) {
            } else {
              stream->mAvoidDiffCheck = true;
            }
          }
        }
      } else {
        stream->mGooseAlarmsQueueMtx.unlock();
      }
      int elapsed_time_ns =
          PROTECTION_THREAD_PERIOD -
          std::chrono::duration<double, std::nano>(
              std::chrono::high_resolution_clock::now() - curnt_time)
              .count();

      struct timespec req = {
          (int)(elapsed_time_ns / 1000000000), /* secs (Must be Non-Negative) */
          (elapsed_time_ns) /* nano (Must be in range of 0 to 999999999) */
      };

      if (elapsed_time_ns > 0) {
        clock_nanosleep(CLOCK_MONOTONIC, 0, &req, NULL);
      }
    }
  }
}

strm::strm(std::string streamId, int state, uint16_t samplingRate,
           streamMetaData strmMetaData)
    : mStreamId(streamId), mStreamState(state),
      mPubSubClient("stream" + streamId +
                    std::to_string(std::chrono::high_resolution_clock::now()
                                       .time_since_epoch()
                                       .count())),
      mPowerAnalysis(200, &mPubSubClient), mFreqHz(CFG_FREQUENCY),
      mSamplingRate(samplingRate), mNumWavesDb(CFG_NUM_WAVES_TO_DB),
      mPrevSampleCount(0), mPrevAsduVoltage(0), mSockFd(-1), mWroteToCsv(false),
      mWroteToDb(false), mFftExecState(FFT_EXEC_STATE_NOT_STARTED) {
  LOG_INFO("Starting Stream" << mStreamId);
  mqtt::connect_options connOpts;
  connOpts.set_clean_session(false);
  connOpts.set_automatic_reconnect(true);

  mCallback = new StreamCallback(this, *mPubSubClient.mClient, connOpts,
                                 &mPowerAnalysis);
  mPubSubClient.mClient->set_callback(*mCallback);

  mPubSubClient.Connect();

  mNumPktsDrop = 0;
  mSampleCountOfLastAsduInCsv =
      (mFreqHz * mSamplingRate) - (mNumWavesDb * mSamplingRate) - 1;
  mSampleCountOfLastAsduInDb = (mFreqHz * mSamplingRate) - 1;

  mPowerAnalysis.PowerConfig(strmMetaData);

  mStreamThread = std::thread(strmThrdRoutine, (void *)this);

  std::string threadName = "stream" + mStreamId;
  int rc =
      pthread_setname_np(mStreamThread.native_handle(), threadName.c_str());
  if (rc != 0) {
    LOG_ERR("Error setting stream thread name");
  }
  mStreamThread.detach();

  mStreamProtectionThread =
      std::thread(protectionFuncThrdRoutine, (void *)this);
  threadName = "protection_" + mStreamId;
  rc = pthread_setname_np(mStreamProtectionThread.native_handle(),
                          threadName.c_str());
  if (rc != 0) {
    LOG_ERR("Error setting protection_ thread name");
  }

  struct sched_param sched_params;
  sched_params.sched_priority = 90;
  rc = pthread_setschedparam(mStreamProtectionThread.native_handle(),
                             SCHED_FIFO, &sched_params);
  if (rc != 0) {
    LOG_ERR("Error setting stream schedparam");
  }
  mStreamProtectionThread.detach();

  mAvoidDiffCheck = false;
  mSkipTimestamp = std::chrono::high_resolution_clock::now();
}

void strm::setStrmState(int state) {
  mQueueMtx.lock();
  mStreamState = state;
  mQueueMtx.unlock();
}

int strm::getStrmState(void) { return mStreamState; }

int strm::enqStrmData(streamData data) {
  std::unique_lock<std::mutex> uniq_lk(mQueueMtx);
  mStreamDataQueue.push(data);
  uniq_lk.unlock();

  mQueueCond.notify_one();

  return (0);
}

int strm::deqStrmData(streamData &data) {
  std::unique_lock<std::mutex> uniq_lk(mQueueMtx);

  while (mStreamDataQueue.empty()) {
    mQueueCond.wait(uniq_lk);
  }

  if (!mStreamDataQueue.empty()) {
    data = mStreamDataQueue.front();
    mStreamDataQueue.pop();

    uniq_lk.unlock();
    return (0);
  }

  uniq_lk.unlock();
  return (-1);
}

void *strm::strmThrdRoutine(void *param) {
  LOG_INFO("Starting Stream Thread");
  strm *stream = (strm *)param;
  if (nullptr != stream) {
    stream->prcsStrmData();
  }
}

void strm::prcsStrmData(void) {
  streamData spd;
  int index;
  std::string asdu_json;

  LOG_INFO("mSampleCountOfLastAsduInCsv = "
           << mSampleCountOfLastAsduInCsv
           << "\nmSampleCountOfLastAsduInDb  = " << mSampleCountOfLastAsduInDb);

  while (1) {
    if (0 == deqStrmData(spd)) {
      switch (spd.dataType) {
      case STRM_DATA_TYPE_ASDU: {
        asdu *asduData = (asdu *)spd.data;

        if ((asduData->smpCnt - mPrevSampleCount) > 1) {
          // packet drop identified
          int diff = (asduData->smpCnt - mPrevSampleCount);
          mNumPktsDrop = mNumPktsDrop + diff - 1;
        }

        if (asduData->smpCnt < mPrevSampleCount) {
          if (mNumPktsDrop > 0) {
            LOG_INFO("Packets dropped in 1 set (strmId - "
                     << mStreamId << "): " << mNumPktsDrop);
          }
          mNumPktsDrop = 0;
          if (!mWroteToCsv) {
            mJsonUtil.convertToJson(mStreamId, asdu_json);
          }

          if (!mWroteToDb) {
            mJsonUtil.convertToJson(mStreamId, asdu_json);
            mDataSrvClient.tcp_soc_send_data(asdu_json.c_str(),
                                             asdu_json.length(), mStreamId);
          }

          mWroteToCsv = false;
          mWroteToDb = false;

          mJsonUtil.builderUtil(asduData);
        } else {
          if (asduData->smpCnt < mSampleCountOfLastAsduInCsv) {
            mJsonUtil.builderUtil(asduData);
          } else if (asduData->smpCnt == mSampleCountOfLastAsduInCsv) {
            mJsonUtil.builderUtil(asduData);
            mJsonUtil.convertToJson(mStreamId, asdu_json);
            mWroteToCsv = true;
          } else if (asduData->smpCnt > mSampleCountOfLastAsduInCsv) {
            if (mWroteToCsv == false) {
              mJsonUtil.convertToJson(mStreamId, asdu_json);
              mWroteToCsv = true;
            }

            mJsonUtil.builderUtil(asduData);

            if (asduData->smpCnt == mSampleCountOfLastAsduInDb) {

              mJsonUtil.convertToJson(mStreamId, asdu_json);
              mDataSrvClient.tcp_soc_send_data(asdu_json.c_str(),
                                               asdu_json.length(), mStreamId);

              mWroteToDb = true;
            }
          }
        }
        mPrevSampleCount = asduData->smpCnt;
        mPowerAnalysis.calc(asduData);

        // check for valid timestamp
        if (asduData->phaseMeasurement[0] >= VOLTAGE_THRESHOLD) {
          mGooseAlarmsQueueMtx.lock();
          threePhase out = threePhase();
          out.t = asduData->t;
          mGooseAlarmsQueue.push(out);
          mGooseAlarmsQueueMtx.unlock();
        }

        delete asduData;
        break;
      }
      default: {
        LOG_INFO("INVALID data type");
      }
      }
    }
  }
  return;
}
