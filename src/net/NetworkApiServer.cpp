#include "net/NetworkApiServer.h"

namespace {
    constexpr unsigned long cleanupIntervalMs = 1000UL;
}

void NetworkApiServer::init() {
    socket_.onEvent(handleEvent_);
    server_.addHandler(&socket_);
    server_.begin();
}

void NetworkApiServer::loop() {
    static unsigned long lastCleanupAt = 0;
    const unsigned long now = millis();
    if (now - lastCleanupAt < cleanupIntervalMs) {
        return;
    }
    lastCleanupAt = now;
    socket_.cleanupClients();
}

void NetworkApiServer::handleEvent_(
    AsyncWebSocket* server,
    AsyncWebSocketClient* client,
    const AwsEventType type,
    void* arg,
    uint8_t* data,
    const size_t len
) {
    (void) server;

    switch (type) {
        case WS_EVT_CONNECT:
            client->text("THEMOONFARM READY");
            break;

        case WS_EVT_DATA: {
            const AwsFrameInfo* info = static_cast<AwsFrameInfo*>(arg);
            const bool isCompleteTextFrame =
                info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT;
            if (isCompleteTextFrame && len == 4 && memcmp(data, "PING", 4) == 0) {
                client->text("PONG");
            }
            break;
        }

        default:
            break;
    }
}
