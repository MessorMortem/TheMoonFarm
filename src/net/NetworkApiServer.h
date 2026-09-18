#ifndef THEMOONFARM_NETWORKAPISERVER_H
#define THEMOONFARM_NETWORKAPISERVER_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>

#include "app/AppState.h"

// The real control/telemetry protocol over WebSocket (/ws): JSON messages, full parity with what the
// removed serial protocol used to offer (see docs/network-api.md). The device pushes a full state
// snapshot to a client on connect and to all connected clients on a timer; clients send write_setting/
// clear_errors/ping requests and get a unicast reply.
class NetworkApiServer {
public:
    explicit NetworkApiServer(FarmState& farmState);

    void init();
    void loop();

private:
    void handleEvent_(
        AsyncWebSocket* server,
        AsyncWebSocketClient* client,
        AwsEventType type,
        void* arg,
        uint8_t* data,
        size_t len
    );
    void handleMessage_(AsyncWebSocketClient* client, const uint8_t* data, size_t len);
    void handleWriteSetting_(AsyncWebSocketClient* client, JsonVariantConst request);
    void handleClearErrors_(AsyncWebSocketClient* client, JsonVariantConst request);

    void buildStatePayload_(JsonDocument& doc) const;
    void addSettings_(JsonObject settings) const;
    void addSensors_(JsonObject sensors) const;
    void addActuators_(JsonObject actuators) const;
    void addErrors_(JsonObject errors) const;

    void sendState_(AsyncWebSocketClient* client);
    void broadcastState_();

    FarmState& farm_;
    AsyncWebServer server_{80};
    AsyncWebSocket socket_{"/ws"};
    unsigned long lastCleanupAt_ = 0;
    unsigned long lastBroadcastAt_ = 0;
};

#endif //THEMOONFARM_NETWORKAPISERVER_H
