/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <chrono>
#include <queue>
#include <sqlite3.h>
#include <stdio.h>
#include <string>
#include <vector>

#include "decoder.h"
#include "logger.h"
#include "mqtt_metadata.h"
#include "sv_parser.h"

Decoder SvParser::mDecoder;
decoderOut SvParser::out;
std::atomic<int> SvParser::mCount;
MQTTMetadata *SvParser::mMetadataConfig;

int SvParser::sqlCallback(void *data, int argc, char **argv, char **azColName) {
  int i;
  streamMetaData config;
  std::string svId = argv[1];
  for (i = 0; i < argc; i++) {
    switch (i) {
    case 0:
      config.id = argv[i];
      break;

    case 1:
      config.streamId = argv[i];
      break;

    case 2:
      config.frequencyPerSecRMS = stoi(argv[i]);
      break;

    case 3:
      config.frequencyPerSecPower = stoi(argv[i]);
      break;

    case 4:
      config.samplesPerPeriod = stoi(argv[i]);
      break;

    case 5:
      config.powerAlarms.turnOn = stoi(argv[i]) ? true : false;
      break;

    case 6:
      config.powerAlarms.min = stoi(argv[i]);
      break;

    case 7:
      config.powerAlarms.max = stoi(argv[i]);
      break;
    case 8:
      config.powerAlarms.sendAlarms = stoi(argv[i]) ? true : false;
      break;

    case 9:
      config.currentRmsAlarms.turnOn = stoi(argv[i]) ? true : false;
      break;

    case 10:
      config.currentRmsAlarms.min = stoi(argv[i]);
      break;

    case 11:
      config.currentRmsAlarms.max = stoi(argv[i]);
      break;
    case 12:
      config.currentRmsAlarms.sendAlarms = stoi(argv[i]) ? true : false;
      break;

    case 13:
      config.voltageRmsAlarms.turnOn = stoi(argv[i]) ? true : false;
      break;

    case 14:
      config.voltageRmsAlarms.min = stoi(argv[i]);
      break;

    case 15:
      config.voltageRmsAlarms.max = stoi(argv[i]);
      break;
    case 16:
      config.voltageRmsAlarms.sendAlarms = stoi(argv[i]) ? true : false;
      break;

    case 17:
      config.startMergingUnit = stoi(argv[i]) ? true : false;
      break;

    default:
      break;
    }
  }
  mMetadataConfig->setConfig(svId, config);
  return 0;
}

SvParser::SvParser(int argc, char **argv) {
  mDpdkCallbacks = new DpdkCallbacks();
  if (!mDpdkClient.connect(mDpdkCallbacks, argc, argv)) {
    LOG_INFO("Could not connect to the Socket");
  } else {
    LOG_INFO("DPDK channel created successfully");
  }

  mCount = 0;
  mMetadataConfig = MQTTMetadata::getInstance();
  // Connecting to MQTT
  mqtt::connect_options connOpts;
  connOpts.set_clean_session(false);
  mCallback = new MqttCallback(*mPubSubClient.mClient, connOpts, &mDecoder);
  mPubSubClient.mClient->set_callback(*mCallback);

  mPubSubClient.Connect();

  // sql
  std::string query =
      "SELECT id, stream_id, rms_waves_per_sec, power_waves_per_sec, "
      "samples_per_period, power_alarm_turnon,min_power, max_power, "
      "enable_power_alarm, c_rms_alarm_turnon, min_c_rms, max_c_rms, "
      "enable_c_rms_alarm, v_rms_alarm_turnon, min_v_rms, max_v_rms, "
      "enable_v_rms_alarm,is_enabled  FROM MERGING_UNIT_MT";

  sqlite3 *DB;
  int rc = sqlite3_open("/data/se/datasrv/data/db/se_demo.db", &DB);
  if (!rc) {
    rc = sqlite3_exec(DB, query.c_str(), sqlCallback, NULL, NULL);
    if (rc == SQLITE_OK) {
      LOG_INFO("loaded config from sql");
      sqlite3_close(DB);
    }
  }
}

void SvParser::MqttCallback::reconnect() {
  std::this_thread::sleep_for(std::chrono::milliseconds(MQTT_SLEEP_DURATION));
  try {
    mClient.connect(mConnectionOptions, nullptr, *this);
  } catch (const mqtt::exception &exc) {
    LOG_ERR(exc.what());
    exit(1);
  }
}

void SvParser::MqttCallback::on_failure(const mqtt::token &tok) {
  LOG_INFO("Connection attempt failed");
  if (++mRetry > N_RETRY_ATTEMPTS) {
    delete this;
  } else {
    std::this_thread::sleep_for(std::chrono::milliseconds(MQTT_SLEEP_DURATION));
    reconnect();
  }
}

// (Re)connection success
void SvParser::MqttCallback::connected(const std::string &cause) {
  mClient.subscribe(EVENT_TOPIC_STREAM_METADATA, QOS, nullptr, mSubListener);
  mClient.subscribe(EVENT_TOPIC_STREAM_METADATA_CONTROL, QOS, nullptr,
                    mSubListener);
}

// Callback for when the connection is lost.
void SvParser::MqttCallback::connection_lost(const std::string &cause) {
  std::this_thread::sleep_for(std::chrono::milliseconds(MQTT_SLEEP_DURATION));
  LOG_INFO("Connection lost");
  if (!cause.empty()) {
    LOG_ERR("\tcause: " << cause);
  }
  LOG_INFO("Reconnecting...");
  mRetry = 0;
  reconnect();
}

// Callback for when a message arrives.
void SvParser::MqttCallback::message_arrived(mqtt::const_message_ptr msg) {
  LOG_INFO("SV Parser Message arrived");
  if (std::string(EVENT_TOPIC_STREAM_METADATA_CONTROL)
          .compare(msg->get_topic()) ||
      std::string(EVENT_TOPIC_STREAM_METADATA).compare(msg->get_topic())) {
    LOG_INFO("\ttopic: '" << msg->get_topic() << "'");
    LOG_DEBUG("\tpayload: '" << msg->to_string() << "'");

    streamMetaData stm;
    mJsonUtil.parseJSON(msg->to_string().c_str(), stm);
    mMetadataConfig->setConfig(stm.streamId, stm);
  }
}

/// @brief
void SvParser::DpdkCallbacks::onConnected() { mDecoder.beginDecoder(); }
void SvParser::DpdkCallbacks::onDisconnected() {}
/// @brief
/// @param data
/// @param length
/// @param timestamp
void SvParser::DpdkCallbacks::onMessageReceived(
    uint8_t *data, size_t length,
    std::chrono::high_resolution_clock::time_point timestamp) {
  mDecoder.enqueueEthernetData(data, length, timestamp);
  mCount++;
}