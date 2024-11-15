/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef MQTT_METADATA_H
#define MQTT_METADATA_H

#include <iostream>
#include <mutex>
#include <unordered_map>

#include "config.h"
#include "logger.h"

class MQTTMetadata {
  static MQTTMetadata *mInstance;
  static std::mutex mInstanceMtx;
  std::mutex mConfigMtx;
  std::unordered_map<std::string, streamMetaData> mStreamConfigMap;
  MQTTMetadata() {}

public:
  MQTTMetadata(const MQTTMetadata &m) = delete;
  void setConfig(std::string streamId, streamMetaData &config);
  void getConfig(std::string streamId, streamMetaData &config);
  static MQTTMetadata *getInstance();
};

#endif /* MQTT_METADATA_H */