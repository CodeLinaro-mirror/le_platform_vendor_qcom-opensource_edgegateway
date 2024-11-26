/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef CONFIG_H
#define CONFIG_H

#include <chrono>
#include <cstring>
#include <ctime>
#include <stdint.h>
#include <string>
#include <vector>

#define CFG_NUM_WAVES_TO_DB 1
#define CFG_FREQUENCY 50
#define CFG_SMAPLIMG_RATE 80
#define CFG_ETH_PACKET_MAX 800

#define MAX_SVID_LENGTH 128
#define MAX_PHASE_MEASUREMENT_LENGTH 8

#define MIN_PACKET_SIZE 20
#define INVALID (-1)
#define MAX_ETH_ADDR_LEN 6

#define UNKNOWN_ETHER_TYPE 0
#define VALID_ETHER_TYPE_SV 1
#define VALID_ETHER_TYPE_GOOSE 2
#define VALID_ETHER_TYPE_MAGIC 3
#define VALID_ETHER_TYPE_FAULTY 4

typedef struct alarms {
  bool turnOn;
  int64_t min;
  int64_t max;
  bool sendAlarms;
} alarms;

typedef struct streamMetaData {
  std::string id;
  std::string streamId;
  int64_t frequencyPerSecRMS;
  int64_t frequencyPerSecPower;
  int64_t samplesPerPeriod;
  alarms powerAlarms;
  alarms currentRmsAlarms;
  alarms voltageRmsAlarms;
  bool mergingUnitStatus;
  bool startMergingUnit;
  bool deleteMergingUnit;
  streamMetaData() {
    streamId = "";
    id = "";
  }
} streamMetaData;

typedef struct asdu {
  char svId[MAX_SVID_LENGTH];
  uint16_t svIdLength;
  uint16_t smpCnt;
  int32_t phaseMeasurement[MAX_PHASE_MEASUREMENT_LENGTH];
  std::chrono::high_resolution_clock::time_point t;

  asdu() {}

  asdu(const asdu &asdu) {
    memcpy(svId, &(asdu.svId), sizeof(svId));
    svIdLength = asdu.svIdLength;
    memcpy(phaseMeasurement, &(asdu.phaseMeasurement),
           sizeof(phaseMeasurement));
    smpCnt = asdu.smpCnt;
    t = asdu.t;
  }

} asdu;

#endif /* CONFIG_H */