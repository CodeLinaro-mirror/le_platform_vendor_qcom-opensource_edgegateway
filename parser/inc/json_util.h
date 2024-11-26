/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef JSON_UTIL_H
#define JSON_UTIL_H

#include <atomic>
#include <sstream>
#include <string>

#include "config.h"

class JsonUtil {
public:
  JsonUtil();
  ~JsonUtil();
  void builderUtil(asdu *asdu);
  void convertToJson(std::string svId, std::string &ret);
  void parseJSON(const char *in, streamMetaData &ret);

private:
  std::atomic<int> mBuilderAsduCnt;
  std::stringstream mBuilderCa, mBuilderCb, mBuilderCc, mBuilderCn;
  std::stringstream mBuilderVa, mBuilderVb, mBuilderVc, mBuilderVn;
};

#endif /* JSON_UTIL_H */
