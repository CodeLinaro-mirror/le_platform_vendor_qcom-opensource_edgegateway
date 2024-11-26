/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <chrono>
#include <cmath>
#include <iostream>
#include <pthread.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>
#include <unistd.h>

#include "logger.h"
#include "power.h"
#include "pub_sub.h"

PowerAnalysis::PowerAnalysis(uint64_t sampleCount, PubSub *client) {
  mRMSSampleCount = sampleCount;
  mPowerSampleCount = sampleCount;
  mRMSCurrentCount = 0;
  LOG_INFO("Sample count set as " << sampleCount);
  mPubSubClient = client;
}

void PowerAnalysis::PowerConfig(streamMetaData &config) {

  LOG_INFO("PowerConfig::streamID" << config.streamId);

  if ((config.frequencyPerSecRMS != mThreshold.frequencyPerSecRMS) ||
      (config.samplesPerPeriod != mThreshold.samplesPerPeriod)) {
    if (config.frequencyPerSecRMS != 0 && config.samplesPerPeriod != 0) {
      mRMSSampleCount = uint64_t((config.samplesPerPeriod * SIGNALFREG) /
                                 config.frequencyPerSecRMS);
    }
    mAsduMtx.lock();
    ComputeRMS();
    mRMSCurrentCount = 0;

    mAsduMtx.unlock();
  }

  mThreshold = config;
  LOG_TRACE("in mPower config exit:" << mThreshold.powerAlarms.max);
}

void PowerAnalysis::calc(asdu *sample) {
  // Comparing if previous threshold values are changed
  mAsduMtx.lock();
  mAsdus[mRMSCurrentCount] = *sample;
  // Adding up values as when we get the samples
  mCurrentRMS.phaseA += pow(
      (mAsdus[mRMSCurrentCount].phaseMeasurement[0] / CURRENT_SCALING_FACTOR),
      2);
  mCurrentRMS.phaseB += pow(
      (mAsdus[mRMSCurrentCount].phaseMeasurement[1] / CURRENT_SCALING_FACTOR),
      2);
  mCurrentRMS.phaseC += pow(
      (mAsdus[mRMSCurrentCount].phaseMeasurement[2] / CURRENT_SCALING_FACTOR),
      2);
  mCurrentRMS.phaseN += pow(
      (mAsdus[mRMSCurrentCount].phaseMeasurement[3] / CURRENT_SCALING_FACTOR),
      2);

  mVoltageRMS.phaseA += pow(
      (mAsdus[mRMSCurrentCount].phaseMeasurement[4] / VOLTAGE_SCALING_FACTOR),
      2);
  mVoltageRMS.phaseB += pow(
      (mAsdus[mRMSCurrentCount].phaseMeasurement[5] / VOLTAGE_SCALING_FACTOR),
      2);
  mVoltageRMS.phaseC += pow(
      (mAsdus[mRMSCurrentCount].phaseMeasurement[6] / VOLTAGE_SCALING_FACTOR),
      2);
  mVoltageRMS.phaseN += pow(
      (mAsdus[mRMSCurrentCount].phaseMeasurement[7] / VOLTAGE_SCALING_FACTOR),
      2);

  // Calculating the instantanous power
  mPower.phaseA +=
      (mAsdus[mRMSCurrentCount].phaseMeasurement[0] / CURRENT_SCALING_FACTOR) *
      (mAsdus[mRMSCurrentCount].phaseMeasurement[4] / VOLTAGE_SCALING_FACTOR);
  mPower.phaseB +=
      (mAsdus[mRMSCurrentCount].phaseMeasurement[1] / CURRENT_SCALING_FACTOR) *
      (mAsdus[mRMSCurrentCount].phaseMeasurement[5] / VOLTAGE_SCALING_FACTOR);
  mPower.phaseC +=
      (mAsdus[mRMSCurrentCount].phaseMeasurement[2] / CURRENT_SCALING_FACTOR) *
      (mAsdus[mRMSCurrentCount].phaseMeasurement[6] / VOLTAGE_SCALING_FACTOR);
  mPower.phaseN +=
      (mAsdus[mRMSCurrentCount].phaseMeasurement[3] / CURRENT_SCALING_FACTOR) *
      (mAsdus[mRMSCurrentCount].phaseMeasurement[7] / VOLTAGE_SCALING_FACTOR);

  mRMSCurrentCount++;

  if (mRMSCurrentCount >= mRMSSampleCount) {
    ComputeRMS();
  }
  mAsduMtx.unlock();
}

void PowerAnalysis::ComputeRMS() {
  // Calculating the Current RMS in kA
  mCurrentRMS.phaseA = sqrt(mCurrentRMS.phaseA / mRMSCurrentCount);
  mCurrentRMS.phaseB = sqrt(mCurrentRMS.phaseB / mRMSCurrentCount);
  mCurrentRMS.phaseC = sqrt(mCurrentRMS.phaseC / mRMSCurrentCount);
  mCurrentRMS.phaseN = sqrt(mCurrentRMS.phaseN / mRMSCurrentCount);
  mCurrentRMS.avg = (mCurrentRMS.phaseA + mCurrentRMS.phaseB +
                     mCurrentRMS.phaseC + mCurrentRMS.phaseN) /
                    4;

  // Calculating the average Voltage RMS in kV
  mVoltageRMS.phaseA = sqrt(mVoltageRMS.phaseA / mRMSCurrentCount);
  mVoltageRMS.phaseB = sqrt(mVoltageRMS.phaseB / mRMSCurrentCount);
  mVoltageRMS.phaseC = sqrt(mVoltageRMS.phaseC / mRMSCurrentCount);
  mVoltageRMS.phaseN = sqrt(mVoltageRMS.phaseN / mRMSCurrentCount);
  mVoltageRMS.avg = (mVoltageRMS.phaseA + mVoltageRMS.phaseB +
                     mVoltageRMS.phaseC + mVoltageRMS.phaseN) /
                    4;

  // Calculating the average power in KWatt
  mPower.phaseA = mPower.phaseA / mRMSCurrentCount;
  mPower.phaseB = mPower.phaseB / mRMSCurrentCount;
  mPower.phaseC = mPower.phaseC / mRMSCurrentCount;
  mPower.phaseN = mPower.phaseN / mRMSCurrentCount;
  mPower.avg =
      (mPower.phaseA + mPower.phaseB + mPower.phaseC + mPower.phaseN) / 4;

  std::string payload;
  // Sending RMS Data
  payload = mRMSJSON();
  mPubSubClient->Publish(EVENT_TOPIC_PARSER_RMS, payload.c_str(),
                         payload.length());

  // Checking for Power alerts
  if (mPower.avg > mThreshold.powerAlarms.max ||
      mPower.avg < mThreshold.powerAlarms.min) {
    payload = mPowerAlertJSON();
    mPubSubClient->Publish(EVENT_TOPIC_ALERT_POWER, payload.c_str(),
                           payload.length());
  }

  if (mVoltageRMS.avg > mThreshold.voltageRmsAlarms.max ||
      mVoltageRMS.avg < mThreshold.voltageRmsAlarms.min) {
    payload = mVoltageRMSAlertJSON();
    mPubSubClient->Publish(EVENT_TOPIC_ALERT_POWER, payload.c_str(),
                           payload.length());
  }

  if (mCurrentRMS.avg > mThreshold.currentRmsAlarms.max ||
      mCurrentRMS.avg < mThreshold.currentRmsAlarms.min) {
    payload = mCurrentRMSAlertJSON();
    mPubSubClient->Publish(EVENT_TOPIC_ALERT_POWER, payload.c_str(),
                           payload.length());
  }

  mRMSCurrentCount = 0;

  // Clearing the values
  mVoltageRMS = threePhase{0, 0, 0, 0, 0};
  mCurrentRMS = threePhase{0, 0, 0, 0, 0};
  mPower = threePhase{0, 0, 0, 0, 0};
}

std::string PowerAnalysis::mRMSJSON() {

  rapidjson::StringBuffer s;
  rapidjson::Writer<rapidjson::StringBuffer> svWriter(s);
  std::chrono::milliseconds ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch());

  svWriter.StartObject();
  svWriter.Key("id");
  svWriter.String(mThreshold.streamId.c_str());
  svWriter.Key("time");
  svWriter.Int64(ms.count());
  svWriter.Key("currentRMS");
  svWriter.Double(mCurrentRMS.avg);
  svWriter.Key("voltageRMS");
  svWriter.Double(mVoltageRMS.avg);
  svWriter.Key("power");
  svWriter.Double(mPower.avg);
  svWriter.EndObject();

  return s.GetString();
}

std::string PowerAnalysis::mVoltageRMSAlertJSON() {
  rapidjson::StringBuffer s;
  rapidjson::Writer<rapidjson::StringBuffer> svWriter(s);
  std::chrono::milliseconds ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch());

  svWriter.StartObject();
  svWriter.Key("id");
  svWriter.String(mThreshold.streamId.c_str());
  svWriter.Key("time");
  svWriter.Int64(ms.count());
  svWriter.Key("val");
  svWriter.Double(mVoltageRMS.avg);
  svWriter.Key("type");
  svWriter.String("VoltageRMS");
  svWriter.Key("th");
  svWriter.StartObject();
  svWriter.Key("min");
  svWriter.Int64(mThreshold.voltageRmsAlarms.min);
  svWriter.Key("max");
  svWriter.Int64(mThreshold.voltageRmsAlarms.max);
  svWriter.EndObject();
  svWriter.EndObject();

  return s.GetString();
}

std::string PowerAnalysis::mCurrentRMSAlertJSON() {
  rapidjson::StringBuffer s;
  rapidjson::Writer<rapidjson::StringBuffer> svWriter(s);
  std::chrono::milliseconds ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch());

  svWriter.StartObject();
  svWriter.Key("id");
  svWriter.String(mThreshold.streamId.c_str());
  svWriter.Key("time");
  svWriter.Int64(ms.count());
  svWriter.Key("val");
  svWriter.Double(mCurrentRMS.avg);
  svWriter.Key("type");
  svWriter.String("CurrentRMS");
  svWriter.Key("th");
  svWriter.StartObject();
  svWriter.Key("min");
  svWriter.Int64(mThreshold.currentRmsAlarms.min);
  svWriter.Key("max");
  svWriter.Int64(mThreshold.currentRmsAlarms.max);
  svWriter.EndObject();
  svWriter.EndObject();

  return s.GetString();
}

std::string PowerAnalysis::mPowerAlertJSON() {
  rapidjson::StringBuffer s;
  rapidjson::Writer<rapidjson::StringBuffer> svWriter(s);
  std::chrono::milliseconds ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::system_clock::now().time_since_epoch());

  svWriter.StartObject();
  svWriter.Key("id");
  svWriter.String(mThreshold.streamId.c_str());
  svWriter.Key("time");
  svWriter.Int64(ms.count());
  svWriter.Key("val");
  svWriter.Double(mPower.avg);
  svWriter.Key("type");
  svWriter.String("Power");
  svWriter.Key("th");
  svWriter.StartObject();
  svWriter.Key("min");
  svWriter.Int64(mThreshold.powerAlarms.min);
  svWriter.Key("max");
  svWriter.Int64(mThreshold.powerAlarms.max);
  svWriter.EndObject();
  svWriter.EndObject();

  return s.GetString();
}
