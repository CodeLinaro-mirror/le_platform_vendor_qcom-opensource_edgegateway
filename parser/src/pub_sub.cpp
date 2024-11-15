/*
 * Copyright (c) 2024 Qualcomm Innovation Center, Inc. All rights reserved.
 * SPDX-License-Identifier: BSD-3-Clause-Clear
 */

#include <chrono>
#include <string>

#include "pub_sub.h"
#include "logger.h"

PubSub::PubSub() {
  std::string client_id_random =
      CLIENT_ID +
      std::to_string(
          std::chrono::high_resolution_clock::now().time_since_epoch().count());
  mClient = new mqtt::async_client(SERVER_ADDRESS, client_id_random);
}

PubSub::PubSub(std::string clientId) {
  mClient = new mqtt::async_client(SERVER_ADDRESS, clientId);
}

void PubSub::Connect() {
  auto connectionOptions = mqtt::connect_options_builder().clean_session().finalize();

  connectionOptions.set_automatic_reconnect(true);

  try {
    LOG_INFO("Connecting...");
    mqtt::token_ptr conntok = mClient->connect(connectionOptions);
    LOG_INFO("Waiting for the connection...");
    conntok->wait_for(TIMEOUT);
    LOG_INFO("Connected to MQTT Server");
    mIsConnected = true;
  } catch (const mqtt::exception &exc) {
    LOG_ERR_LONG(exc.what());
  }
}

void PubSub::Close() {
  // Disconnect
  LOG_INFO("\nDisconnecting...");
  mClient->disconnect()->wait();
  LOG_INFO("MQTT Disconnected");
}

void PubSub::Publish(std::string topic, const void *payload, int payloadSize) {
  try {
    mqtt::delivery_token_ptr pubtok;
    pubtok = mClient->publish(topic, payload, payloadSize, QOS, false);
    pubtok->wait_for(TIMEOUT);

    auto toks = mClient->get_pending_delivery_tokens();
  } catch (const mqtt::exception &exc) {
    LOG_ERR_LONG(exc.what());
  }
}

void PubSub::PublishRetained(std::string topic, const void *payload,
                             int payloadSize) {
  try {
    mqtt::delivery_token_ptr pubtok;
    pubtok = mClient->publish(topic, payload, payloadSize, QOS, true);
    pubtok->wait_for(TIMEOUT);

    auto toks = mClient->get_pending_delivery_tokens();
  } catch (const mqtt::exception &exc) {
    LOG_ERR_LONG(exc.what());
  }
}

bool PubSub::Subscribe(std::string topic, CustomCallback &listener) {
  bool success = true;
  if (!mIsConnected)
    success = false;
  mClient->subscribe(topic, QOS, nullptr, listener.mSubListener);
  return success;
}
