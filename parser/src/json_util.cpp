/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>
#include <sstream>
#include <string>
#include <time.h>

#include "json_util.h"

JsonUtil::JsonUtil() : mBuilderAsduCnt(0) {

  mBuilderCa.clear();
  mBuilderCb.clear();
  mBuilderCc.clear();
  mBuilderCn.clear();
  mBuilderVa.clear();
  mBuilderVb.clear();
  mBuilderVc.clear();
  mBuilderVn.clear();
}

JsonUtil::~JsonUtil() {}

void JsonUtil::builderUtil(asdu *data) {
  asdu *asdu = data;

  if (mBuilderAsduCnt != 0) {
    mBuilderCa << ",";
    mBuilderCb << ",";
    mBuilderCc << ",";
    mBuilderCn << ",";
    mBuilderVa << ",";
    mBuilderVb << ",";
    mBuilderVc << ",";
    mBuilderVn << ",";
  }

  mBuilderCa << asdu->phaseMeasurement[0];
  mBuilderCb << asdu->phaseMeasurement[1];
  mBuilderCc << asdu->phaseMeasurement[2];
  mBuilderCn << asdu->phaseMeasurement[3];
  mBuilderVa << asdu->phaseMeasurement[4];
  mBuilderVb << asdu->phaseMeasurement[5];
  mBuilderVc << asdu->phaseMeasurement[6];
  mBuilderVn << asdu->phaseMeasurement[7];

  mBuilderAsduCnt++;
}

void JsonUtil::convertToJson(std::string svId, std::string &ret) {
  time_t timestamp;
  timestamp = time(NULL);

  std::stringstream data;
  data << "cv" << "," << "id=" << svId << " " << "ca=" << "\""
       << mBuilderCa.str() << "\"" << "," << "cb=" << "\"" << mBuilderCb.str()
       << "\"" << "," << "cc=" << "\"" << mBuilderCc.str() << "\"" << ","
       << "cn=" << "\"" << mBuilderCn.str() << "\"" << "," << "va=" << "\""
       << mBuilderVa.str() << "\"" << "," << "vb=" << "\"" << mBuilderVb.str()
       << "\"" << "," << "vc=" << "\"" << mBuilderVc.str() << "\"" << ","
       << "vn=" << "\"" << mBuilderVn.str() << "\"" << " " << timestamp;

  rapidjson::StringBuffer s;
  rapidjson::Writer<rapidjson::StringBuffer> svWriter(s);

  std::string str = data.str();

  svWriter.StartObject();
  svWriter.Key("streamId");
  svWriter.String(svId.c_str());
  svWriter.Key("data");
  svWriter.String(str.c_str());
  svWriter.EndObject();

  ret = s.GetString();

  // Reset the stringstream objects for next set of waves
  mBuilderCa.str("");
  mBuilderCb.str("");
  mBuilderCc.str("");
  mBuilderCn.str("");
  mBuilderVa.str("");
  mBuilderVb.str("");
  mBuilderVc.str("");
  mBuilderVn.str("");

  mBuilderCa.clear();
  mBuilderCb.clear();
  mBuilderCc.clear();
  mBuilderCn.clear();
  mBuilderVa.clear();
  mBuilderVb.clear();
  mBuilderVc.clear();
  mBuilderVn.clear();

  mBuilderAsduCnt = 0;
}

void JsonUtil::parseJSON(const char *in, streamMetaData &ret) {
  rapidjson::Document d;
  d.Parse(in);

  ret.id = d["id"].GetString();
  ret.streamId = d["streamId"].GetString();
  ret.frequencyPerSecRMS = d["frequencyPerSecRMS"].GetInt64();
  ret.frequencyPerSecPower = d["frequencyPerSecPower"].GetInt64();
  ret.samplesPerPeriod = d["samplesPerPeriod"].GetInt64();
  ret.mergingUnitStatus = d["muStatus"].GetBool();
  ret.startMergingUnit = d["startMU"].GetBool();
  ret.deleteMergingUnit = d["deleteMU"].GetBool();
  ret.voltageRmsAlarms.turnOn =
      d["voltageRmsAlarms"].GetObject()["turnOn"].GetBool();
  ret.voltageRmsAlarms.min =
      d["voltageRmsAlarms"].GetObject()["minRms"].GetInt64();
  ret.voltageRmsAlarms.max =
      d["voltageRmsAlarms"].GetObject()["maxRms"].GetInt64();
  ret.voltageRmsAlarms.sendAlarms =
      d["voltageRmsAlarms"].GetObject()["sendAlarms"].GetBool();

  ret.currentRmsAlarms.turnOn =
      d["currentRmsAlarms"].GetObject()["turnOn"].GetBool();
  ret.currentRmsAlarms.min =
      d["currentRmsAlarms"].GetObject()["minRms"].GetInt64();
  ret.currentRmsAlarms.max =
      d["currentRmsAlarms"].GetObject()["maxRms"].GetInt64();
  ret.currentRmsAlarms.sendAlarms =
      d["currentRmsAlarms"].GetObject()["sendAlarms"].GetBool();

  ret.powerAlarms.turnOn = d["powerAlarms"].GetObject()["turnOn"].GetBool();
  ret.powerAlarms.min = d["powerAlarms"].GetObject()["minPower"].GetInt64();
  ret.powerAlarms.max = d["powerAlarms"].GetObject()["maxPower"].GetInt64();
  ret.powerAlarms.sendAlarms =
      d["powerAlarms"].GetObject()["sendAlarms"].GetBool();

  return;
}