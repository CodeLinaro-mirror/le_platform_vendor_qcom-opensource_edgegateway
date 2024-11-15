/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef PUB_SUB_H
#define PUB_SUB_H

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mqtt/async_client.h>
#include <pthread.h>
#include <string>
#include <thread>
#include <unistd.h>

#include "logger.h"

#define MQTT_SERVER "192.168.122.2"
#define MQTT_PORT "1883"
#define SERVER_ADDRESS "tcp://" MQTT_SERVER ":" MQTT_PORT
#define CLIENT_ID "parser"
#define QOS 1
#define N_RETRY_ATTEMPTS 1
#define TIMEOUT std::chrono::seconds(1)
#define EVENT_TOPIC_STREAM_METADATA "/feature/muconfig/info"
#define EVENT_TOPIC_STREAM_METADATA_CONTROL "/feature/muconfig/streamControl"
#define EVENT_TOPIC_PARSER_STATUS "/parser/status"
#define EVENT_TOPIC_PARSER_RMS "/parser/rms"
#define EVENT_TOPIC_ALERT_PACKET_DROP "/alert/packetdrop"
#define EVENT_TOPIC_ALERT_LOST_CONNECTION "/alert/nopackets"
#define EVENT_TOPIC_ALERT_RMS "/alert/rms"
#define EVENT_TOPIC_ALERT_POWER "/alert/power"
#define EVENT_TOPIC_ALERT_CURRENT "/alert/current"
#define EVENT_TOPIC_ALERT_VOLTAGE "/alert/voltage"

/* Callbacks for the success or failures of requested actions.
 * This could be used to initiate further action, but here we just log the
 * results to the console
 */

class ActionListener : public virtual mqtt::iaction_listener {
  std::string mName;

protected:
  void on_failure(const mqtt::token &tok) override {
    LOG_ERR(mName << " failure");
    if (tok.get_message_id() != 0) {
      LOG_ERR(" for token: [" << tok.get_message_id() << "]");
    }
    std::cout << std::endl;
  }

  void on_success(const mqtt::token &tok) override {
    LOG_INFO(mName << " success");
    if (tok.get_message_id() != 0) {
      LOG_INFO(" for token: [" << tok.get_message_id() << "]");
    }
    auto top = tok.get_topics();
    if (top && !top->empty()) {
      LOG_INFO("\ttoken topic: '" << (*top)[0] << "', ...");
    }
    std::cout << std::endl;
  }

public:
  ActionListener(const std::string &name) : mName(name) {}
  ActionListener() {}
};

/*
 * Local callback & listener class for use with the client connection.
 * This is primarily intended to receive messages, but it will also monitor
 * the connection to the broker. If the connection is lost, it will attempt
 * to restore the connection and re-subscribe to the topic.
 */

class CustomCallback : public virtual mqtt::callback {
  // The MQTT client
  mqtt::async_client &mClient;

  // Function pointer
  void (*mFunction)(mqtt::const_message_ptr msg);

  // Callback for when a message arrives.
  void message_arrived(mqtt::const_message_ptr msg) override { mFunction(msg); }

  void delivery_complete(mqtt::delivery_token_ptr token) override {}

public:
  // An action listener to display the result of actions.
  ActionListener mSubListener;
  CustomCallback(mqtt::async_client &cli, std::string streamName,
                  void (*function)(mqtt::const_message_ptr))
      : mClient(cli), mSubListener(streamName), mFunction(function) {}
};

/*
 * A derived action listener for publish events.
 */
class DeliveryActionListener : public ActionListener {
  std::atomic<bool> mDone;

  void on_failure(const mqtt::token &tok) override {
    ActionListener::on_failure(tok);
    mDone = true;
  }

  void on_success(const mqtt::token &tok) override {
    ActionListener::on_success(tok);
    mDone = true;
  }

public:
  DeliveryActionListener() : mDone(false) {}
  bool is_done() const { return mDone; }
};

class PubSub {
private:
  bool mIsConnected = false;

public:
  mqtt::async_client *mClient;
  PubSub();
  PubSub(std::string clientId);
  void Connect();
  bool Subscribe(std::string topic, CustomCallback &mSubListener);
  void Publish(std::string topic, const void *payload, int payloadSize);
  void PublishRetained(std::string topic, const void *payload,
                       int payloadSize);
  void Close();
};

#endif /* PUB_SUB_H */