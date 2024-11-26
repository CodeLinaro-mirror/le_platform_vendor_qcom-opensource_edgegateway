/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include "mqtt_metadata.h"
#include <mutex>

MQTTMetadata *MQTTMetadata::mInstance = NULL;
std::mutex MQTTMetadata::mInstanceMtx;

void MQTTMetadata::setConfig(std::string streamID, streamMetaData &config) {
  std::lock_guard<std::mutex> lock(mConfigMtx);
  mStreamConfigMap[streamID] = config;

  LOG_INFO("Setting config::" << config.streamId);
}
void MQTTMetadata::getConfig(std::string streamID, streamMetaData &config) {
  std::lock_guard<std::mutex> lock(mConfigMtx);
  auto iter = mStreamConfigMap.find(streamID);
  if (iter != mStreamConfigMap.end()) {
    config = iter->second;
  }
}

MQTTMetadata *MQTTMetadata::getInstance() {
  if (mInstance == NULL) {
    std::lock_guard<std::mutex> lock(mInstanceMtx);
    mInstance = new MQTTMetadata();
  }
  return mInstance;
}