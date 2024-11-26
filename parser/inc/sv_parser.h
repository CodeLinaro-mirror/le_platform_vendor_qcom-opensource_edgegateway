/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#ifndef SV_PARSER_H
#define SV_PARSER_H

#include <chrono>
#include <queue>
#include <stdio.h>
#include <string>
#include <thread>

#include "config.h"
#include "decoder.h"
#include "eth_reader.h"
#include "json_util.h"
#include "mqtt_metadata.h"
#include "pub_sub.h"

class SocketClient;

using namespace std;

class SvParser {
public:
  SvParser(int argc, char **argv);
  static std::atomic<int> mCount;
  PubSub mPubSubClient;
  static int sqlCallback(void *data, int argc, char **argv, char **azColName);

private:
  class DpdkCallbacks : public DpdkClient::ICallbacksInterface {
  public:
    void onMessageReceived(
        uint8_t *data, size_t length,
        std::chrono::high_resolution_clock::time_point timestamp) override;
    void onConnected() override;
    void onDisconnected() override;
  };

  /**
   * Local callback & listener class for use with the client connection.
   * This is primarily intended to receive messages, but it will also monitor
   * the connection to the broker. If the connection is lost, it will attempt
   * to restore the connection and re-subscribe to the topic.
   */
  class MqttCallback : public virtual mqtt::callback,
                       public virtual mqtt::iaction_listener {
  public:
    ActionListener mSubListener;
    Decoder *mDecoder;
    MqttCallback(mqtt::async_client &cli, mqtt::connect_options &connOpts,
                 Decoder *decoder)
        : mRetry(0), mClient(cli), mConnectionOptions(connOpts),
          mSubListener("Subscription"), mDecoder(decoder) {}

  private:
    // Counter for the number of connection retries
    int mRetry;
    // The MQTT client
    mqtt::async_client &mClient;
    // Options to use if we need to reconnect
    mqtt::connect_options mConnectionOptions;
    JsonUtil mJsonUtil;
    // An action listener to display the result of actions.
    // This deomonstrates manually reconnecting to the broker by calling
    // connect() again. This is a possibility for an application that keeps
    // a copy of it's original connect_options, or if the app wants to
    // reconnect with different options.
    // Another way this can be done manually, if using the same options, is
    // to just call the async_client::reconnect() method.
    void reconnect();
    // Re-connection failure
    void on_failure(const mqtt::token &tok) override;
    // (Re)connection success
    // Either this or connected() can be used for callbacks.
    void on_success(const mqtt::token &tok) override {}
    // (Re)connection success
    void connected(const std::string &cause) override;
    // Callback for when the connection is lost.
    // This will initiate the attempt to manually reconnect.
    void connection_lost(const std::string &cause) override;
    // Callback for when a message arrives.
    void message_arrived(mqtt::const_message_ptr msg) override;
    void delivery_complete(mqtt::delivery_token_ptr token) override {}
  };

  DpdkClient mDpdkClient;
  DpdkCallbacks *mDpdkCallbacks;
  MqttCallback *mCallback;
  static MQTTMetadata *mMetadataConfig;
  static Decoder mDecoder;
  static decoderOut out;
};
#endif // SV_PARSER_H
