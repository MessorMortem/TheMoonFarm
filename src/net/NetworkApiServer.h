#ifndef THEMOONFARM_NETWORKAPISERVER_H
#define THEMOONFARM_NETWORKAPISERVER_H

#include <Arduino.h>
#include <ESPAsyncWebServer.h>

// Minimal health-check WebSocket endpoint (/ws): greets on connect, replies PONG to PING. This is
// deliberately not the real control/telemetry protocol yet - just proof that the transport works
// end-to-end before designing that.
class NetworkApiServer {
public:
    void init();
    void loop();

private:
    static void handleEvent_(
        AsyncWebSocket* server,
        AsyncWebSocketClient* client,
        AwsEventType type,
        void* arg,
        uint8_t* data,
        size_t len
    );

    AsyncWebServer server_{80};
    AsyncWebSocket socket_{"/ws"};
};

#endif //THEMOONFARM_NETWORKAPISERVER_H
