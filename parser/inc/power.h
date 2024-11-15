/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef POWER_H
#define POWER_H

#include <mutex>
#include <queue>
#include <string>

#include "config.h"
#include "pub_sub.h"

#define CURRENT_SCALING_FACTOR 1000
#define MAX_SAMPLING_COUNT 12800
#define SIGNALFREG 50
#define VOLTAGE_SCALING_FACTOR 100

typedef struct threePhase {
  float phaseA;
  float phaseB;
  float phaseC;
  float phaseN;
  float avg;
  std::chrono::high_resolution_clock::time_point t;
} threePhase;

class PowerAnalysis {
private:
  std::mutex mAsduMtx;
  asdu mAsdus[MAX_SAMPLING_COUNT];
  uint64_t mRMSSampleCount;
  uint64_t mRMSCurrentCount;
  uint64_t mPowerSampleCount;
  uint64_t mPowerCurrentCount;
  threePhase mCurrentRMS;
  threePhase mVoltageRMS;
  threePhase mPower;
  streamMetaData mThreshold;
  std::string mVoltageRMSAlertJSON();
  std::string mCurrentRMSAlertJSON();
  std::string mPowerAlertJSON();
  std::string mRMSJSON();
  PubSub *mPubSubClient;

public:
  PowerAnalysis(){};
  PowerAnalysis(uint64_t sampleCount, PubSub *client);
  ~PowerAnalysis() {}

  void calc(asdu *sample);
  void ComputeRMS(void);
  void PowerConfig(streamMetaData &config);
};

#endif /* POWER_H */