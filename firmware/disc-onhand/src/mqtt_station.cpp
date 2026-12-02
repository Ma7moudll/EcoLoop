#include "mqtt_station.h"

#include <WiFi.h>

#include "config.h"

static MqttStationLayer* g_instance = nullptr;

String MqttStationLayer::topic(const char* suffix) const {
  return String(prefix_) + "/" + code_ + "/" + suffix;
}

MqttStationLayer::MqttStationLayer(const char* code, const char* prefix)
    : code_(code), prefix_(prefix) {
  g_instance = this;
}

void MqttStationLayer::begin() {
  // Join WiFi first — nothing else can reach the broker without it.
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(250);
  }
  String clientId = String("disc-") + code_;
  mqtt_.setServer(MQTT_HOST, MQTT_PORT);
  mqtt_.setCallback(MqttStationLayer::_staticOnMessage);
  mqtt_.setKeepAlive(15);
  mqtt_.setBufferSize(1024);
  // LWT: broker marks the station offline if it vanishes mid-operation.
  String lwt = String("{\"station_id\":\"") + code_ +
               "\",\"status\":\"offline\",\"mechanism\":\"" + STATION_MECHANISM +
               "\"}";
  // Broker username is "station-" + STATION_CODE (infra/mosquitto/acl).
  String user = String(MQTT_USER) + STATION_CODE;
  mqtt_.connect(clientId.c_str(), user.c_str(), MQTT_PASS,
                topic("heartbeat").c_str(), 1, true, lwt.c_str());
}

void MqttStationLayer::reconnect() {
  while (!mqtt_.connected()) {
    begin();
    if (!mqtt_.connected()) delay(2000);
  }
  mqtt_.subscribe(topic("command").c_str(), 1);  // QoS 1 per contract
  flushQueue();
}

void MqttStationLayer::loop() {
  if (!mqtt_.connected()) reconnect();
  mqtt_.loop();
}

bool MqttStationLayer::connected() { return mqtt_.connected(); }

void MqttStationLayer::_staticOnMessage(char* topicStr, byte* payload,
                                        unsigned int len) {
  if (g_instance == nullptr) return;
  JsonDocument doc;
  if (deserializeJson(doc, payload, len)) return;
  const char* kind = doc["command"] | "";
  const char* op = doc["operation_id"] | "";

  if (strcmp(kind, "capture_request") == 0) {
    // Contract §21: a repeated session command for the same operation is
    // ignored.
    if (strncmp(g_instance->lastSessionOperation_, op,
                sizeof(g_instance->lastSessionOperation_)) == 0)
      return;
    strncpy(g_instance->lastSessionOperation_, op,
            sizeof(g_instance->lastSessionOperation_) - 1);
    if (g_instance->onSession)
      g_instance->onSession(op, doc["user_id"] | "");
    return;
  }
  if (strcmp(kind, "classify_result") == 0) {
    if (g_instance->onClassifyResult) g_instance->onClassifyResult(op, doc);
    return;
  }
  if (strcmp(kind, "clear_hold") == 0) {
    if (g_instance->onClearHold) g_instance->onClearHold(op);
    return;
  }
  if (strcmp(kind, "abort") == 0) {
    if (g_instance->onAbort) g_instance->onAbort(op);
    return;
  }
}

static void publishRaw(PubSubClient& client, const String& topic,
                       const String& payload, bool retained) {
  client.publish(topic.c_str(),
                 reinterpret_cast<const uint8_t*>(payload.c_str()),
                 payload.length(), retained);
}

void MqttStationLayer::queueOrPublish(const String& topic,
                                      const String& payload) {
  if (mqtt_.connected()) {
    publishRaw(mqtt_, topic, payload, false);
    return;
  }
  // CLOUD (docs/07 #14): ring-buffer terminal events while offline.
  if (queueCount_ < EVENT_QUEUE_LEN) {
    queue_[(queueHead_ + queueCount_) % EVENT_QUEUE_LEN] = payload;
    queueCount_++;
  }
}

void MqttStationLayer::flushQueue() {
  while (queueCount_ > 0 && mqtt_.connected()) {
    publishRaw(mqtt_, topic("event"), queue_[queueHead_], false);
    queueHead_ = (queueHead_ + 1) % EVENT_QUEUE_LEN;
    queueCount_--;
  }
}

void MqttStationLayer::publishState(const char* operationId, const char* state,
                                    std::function<void(JsonObject&)> extra) {
  JsonDocument doc;
  doc["station_id"] = code_;
  doc["operation_id"] = operationId;
  doc["event"] = "state_changed";
  doc["state"] = state;
  doc["mechanism"] = STATION_MECHANISM;
  if (extra) {
    JsonObject o = doc.to<JsonObject>();
    extra(o);
  }
  String out;
  serializeJson(doc, out);
  queueOrPublish(topic("event"), out);
}

void MqttStationLayer::publishFault(const char* operationId, const char* code,
                                    const char* severity, const char* detail) {
  JsonDocument doc;
  doc["station_id"] = code_;
  doc["operation_id"] = operationId;
  doc["event"] = "fault";
  doc["code"] = code;  // docs/07 canonical named code
  doc["severity"] = severity;
  doc["detail"] = detail;
  doc["mechanism"] = STATION_MECHANISM;
  String out;
  serializeJson(doc, out);
  queueOrPublish(topic("event"), out);
}

void MqttStationLayer::publishClassifyRequest(const char* operationId) {
  JsonDocument doc;
  doc["station_id"] = code_;
  doc["operation_id"] = operationId;
  doc["event"] = "classify_request";
  doc["mechanism"] = STATION_MECHANISM;
  String out;
  serializeJson(doc, out);
  queueOrPublish(topic("event"), out);
}

void MqttStationLayer::publishDepositResult(const char* operationId,
                                            const char* userId,
                                            const char* modelClass, float conf,
                                            uint8_t sector, bool dropConfirmed,
                                            const float fillPct[4],
                                            float weightG, bool weightVerified) {
  JsonDocument doc;
  doc["station_id"] = code_;
  doc["operation_id"] = operationId;
  doc["event"] = "deposit_result";
  doc["status"] = "confirmed";
  doc["mechanism"] = STATION_MECHANISM;
  // SCWT authoritative §6 IoT payload: user_id, class, conf, sector, bin,
  // ts, fill-level snapshot.
  doc["user_id"] = userId;
  doc["class"] = modelClass;
  doc["conf"] = conf;
  doc["sector"] = sector;
  doc["bin"] = sector + 1;  // bins numbered 1..4 (backend positions)
  doc["drop_confirmed"] = dropConfirmed;
  // disc-onhand addition: per-bin load-cell verification (see
  // docs/rotary-onhand.md). weight_g is null when no scale reading exists.
  if (weightG >= 0) doc["weight_g"] = weightG;
  doc["weight_verified"] = weightVerified;
  JsonArray fill = doc["fill_pct"].to<JsonArray>();
  for (uint8_t i = 0; i < 4; ++i) fill.add(fillPct[i]);
  // Backend-contract companions (docs/mqtt-contract.md): the backend is
  // the points authority and keys everything off operation_id.
  doc["actual_position"] = sector + 1;
  doc["mechanism_position"] = sector + 1;
  doc["beam_event_seen"] = dropConfirmed;
  doc["mechanical_confirmed"] = dropConfirmed;
  doc["timestamp"] = static_cast<long long>(millis());
  String out;
  serializeJson(doc, out);
  queueOrPublish(topic("event"), out);
}

void MqttStationLayer::publishTelemetry(float thetaDeg, const char* state,
                                        const float fillPct[4]) {
  JsonDocument doc;
  doc["station_id"] = code_;
  doc["mechanism"] = STATION_MECHANISM;
  doc["state"] = state;
  doc["theta_deg"] = thetaDeg;
  JsonArray fill = doc["fill_pct"].to<JsonArray>();
  for (uint8_t i = 0; i < 4; ++i) fill.add(fillPct[i]);
  doc["timestamp"] = static_cast<long long>(millis());
  String out;
  serializeJson(doc, out);
  if (mqtt_.connected()) publishRaw(mqtt_, topic("sensor"), out, false);
}

void MqttStationLayer::publishHeartbeat(const char* state, float thetaDeg) {
  JsonDocument doc;
  doc["station_id"] = code_;
  doc["status"] = "online";
  doc["mechanism"] = STATION_MECHANISM;
  doc["state"] = state;
  doc["theta_deg"] = thetaDeg;
  doc["uptime_s"] = millis() / 1000;
  String out;
  serializeJson(doc, out);
  if (mqtt_.connected()) publishRaw(mqtt_, topic("heartbeat"), out, true);
}
