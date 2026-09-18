#ifndef THEMOONFARM_NETWORKAPISERVER_H
#define THEMOONFARM_NETWORKAPISERVER_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>

#include "app/AppState.h"
#include "net/SecureChannel.h"

// The real control/telemetry protocol over WebSocket (/ws): JSON messages, full parity with what the
// removed serial protocol used to offer (see docs/network-api.md). Every connection starts with a
// plaintext handshake (SecureChannel) that derives a per-connection session key from a pre-shared
// secret; every message after that - including the very first state snapshot - is AES-256-GCM sealed.
// The device pushes a full state snapshot to a client once its handshake completes and to all
// established clients on a timer; clients send write_setting/clear_errors/ping requests and get a
// unicast reply.
class NetworkApiServer {
public:
    explicit NetworkApiServer(FarmState& farmState);

    void init();
    void loop();

private:
    static constexpr uint8_t maxClientSessions = 4;
    static constexpr unsigned long handshakeTimeoutMs = 5000UL;
    static constexpr size_t maxIncomingCiphertextLen = 512;
    static constexpr size_t plaintextInBufferSize = 512;
    static constexpr size_t plaintextOutBufferCap = 1536;
    static constexpr size_t ciphertextOutBufferSize =
        plaintextOutBufferCap + SecureChannel::counterSize + SecureChannel::tagSize;

    struct ClientSession {
        uint32_t clientId = 0;
        bool inUse = false;
        unsigned long handshakeStartedAtMs = 0;
        SecureChannel channel;
    };

    void handleEvent_(
        AsyncWebSocket* server,
        AsyncWebSocketClient* client,
        AwsEventType type,
        void* arg,
        uint8_t* data,
        size_t len
    );
    void handleHello_(AsyncWebSocketClient* client, ClientSession& session, const uint8_t* data, size_t len);
    void handleMessage_(AsyncWebSocketClient* client, ClientSession& session, const uint8_t* data, size_t len);
    void handleWriteSetting_(AsyncWebSocketClient* client, ClientSession& session, JsonVariantConst request);
    void handleClearErrors_(AsyncWebSocketClient* client, ClientSession& session, JsonVariantConst request);

    void buildStatePayload_(JsonDocument& doc) const;
    void addSettings_(JsonObject settings) const;
    void addSensors_(JsonObject sensors) const;
    void addActuators_(JsonObject actuators) const;
    void addErrors_(JsonObject errors) const;

    void sendState_(AsyncWebSocketClient* client, ClientSession& session);
    void broadcastState_();
    void sendEncrypted_(AsyncWebSocketClient* client, ClientSession& session, const JsonDocument& doc);
    void expireStaleHandshakes_(unsigned long now);

    ClientSession* findSession_(uint32_t clientId);
    ClientSession* allocateSession_(uint32_t clientId);
    void releaseSession_(uint32_t clientId);

    FarmState& farm_;
    AsyncWebServer server_{80};
    AsyncWebSocket socket_{"/ws"};
    unsigned long lastCleanupAt_ = 0;
    unsigned long lastBroadcastAt_ = 0;
    ClientSession sessions_[maxClientSessions];
};

#endif //THEMOONFARM_NETWORKAPISERVER_H
