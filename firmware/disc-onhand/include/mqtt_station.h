// =============================================================================
// MQTT station layer (disc-onhand) — copied from firmware/disc-v1 (same
// topics, same wire contract) with ONE addition: the deposit_result event
// also carries the per-bin load-cell verification (weight_g /
// weight_verified), because this variant restores load cells under the
// stationary bins. Mirrors docs/mqtt-contract.md topics and
// firmware/rotary-v2's layer, adapted for the SCWT disc choreography:
//
//  subscribe: ecoloop/stations/{code}/command
//    - {"command":"capture_request","operation_id":...,"user_id":...}
//        backend opened a deposit session -> run one sort cycle
//    - {"command":"classify_result","operation_id":...,"class":"plastic",
//       "conf":0.87}  (or "class_id" in SCWT order 0=Metal..3=Paper, or
//       {"gate":"hold"} / {"class":null} for an empty capture)
//        the laptop ai-service's answer to our classify_request
//    - {"command":"clear_hold", ...}  attendant cleared a REJECT_HOLD
//    - {"command":"abort", ...}       abort the active cycle safely
//  publish:   .../event     state_changed, classify_request, fault,
//                           deposit_result (the LOG terminal event)
//             .../sensor    telemetry (theta, fill_pct[4])
//             .../heartbeat liveness incl. mechanism = "disc"
//
// Safety (rotary-v2 §20 pattern): broker loss while the disc is moving
// drives the controller to its safe state. Terminal events produced while
// offline are queued and flushed on reconnect (docs/07 #14 CLOUD).
// =============================================================================
#pragma once
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <WiFiClient.h>

#include <functional>

class MqttStationLayer {
 public:
  MqttStationLayer(const char* code, const char* prefix);

  void begin();
  void loop();
  bool connected();

  // Outgoing.
  void publishState(const char* operationId, const char* state,
                    std::function<void(JsonObject&)> extra = {});
  void publishFault(const char* operationId, const char* code,
                    const char* severity, const char* detail = "");
  void publishClassifyRequest(const char* operationId);
  // The LOG event (authoritative §6 fields + backend contract fields).
  // weightG < 0 means "no scale reading" (verification skipped);
  // weightVerified is the load-cell delta check for the target bin.
  void publishDepositResult(const char* operationId, const char* userId,
                            const char* modelClass, float conf, uint8_t sector,
                            bool dropConfirmed, const float fillPct[4],
                            float weightG, bool weightVerified);
  void publishTelemetry(float thetaDeg, const char* state,
                        const float fillPct[4]);
  void publishHeartbeat(const char* state, float thetaDeg);

  // Incoming hooks.
  std::function<void(const char* operationId, const char* userId)> onSession;
  std::function<void(const char* operationId, const JsonDocument& result)>
      onClassifyResult;
  std::function<void(const char* operationId)> onClearHold;
  std::function<void(const char* operationId)> onAbort;

 private:
  void reconnect();
  void flushQueue();
  void queueOrPublish(const String& topic, const String& payload);
  static void _staticOnMessage(char* topic, byte* payload, unsigned int len);
  String topic(const char* suffix) const;

  const char* code_;
  const char* prefix_;
  WiFiClient wifi_;
  PubSubClient mqtt_{wifi_};
  char lastSessionOperation_[40] = {0};  // idempotency guard (contract §21)
  String queue_[8];
  uint8_t queueHead_ = 0, queueCount_ = 0;
};
