#ifndef THEMOONFARM_NETWORKAPISERVER_H
#define THEMOONFARM_NETWORKAPISERVER_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_https_server.h>

#include "app/AppState.h"
#include "app/HistoryStore.h"

// The real control/telemetry protocol over WSS (/ws): JSON messages, full parity with what the
// removed serial protocol used to offer (see docs/network-api.md). Real TLS (esp_https_server, not
// ESPAsyncWebServer - see AGENTS.md "Secure Channel" for why), authenticated by a single pre-shared
// token sent once per connection: encryption/integrity is TLS's job now, not ours. Every connection
// starts unauthenticated; the server ignores everything from it except a matching `auth` message, and
// closes it if that doesn't arrive in time. Once authenticated, it gets a full "state" snapshot and
// then periodic broadcasts, same as before.
class NetworkApiServer {
public:
    NetworkApiServer(FarmState& farmState, HistoryStore& historyStore);

    // Idempotent: a no-op while the server is already running (Wi-Fi reconnects call this again - restarting
    // the server on a port that is already bound used to kill it for good). If the start fails, loop() retries.
    // hostname (e.g. "MoonController-F53A68", no ".local" suffix - see WifiProvisioning::deviceName())
    // is advertised via mDNS once the server starts, so trusted clients can reach it as
    // "<hostname>.local" instead of needing to know its IP.
    void init(const char* hostname);
    void loop();

private:
    static constexpr uint8_t maxClientSessions = 4;
    static constexpr size_t authTokenSize = 32;
    static constexpr unsigned long authTimeoutMs = 5000UL;
    static constexpr unsigned long serverRetryIntervalMs = 10000UL;
    static constexpr size_t maxIncomingFrameLen = 512;
    static constexpr size_t certBufferSize = 1024;
    static constexpr size_t privateKeyBufferSize = 1024;

    struct ClientSession {
        int sockfd = -1;
        bool inUse = false;
        bool authenticated = false;
        unsigned long connectedAtMs = 0;
    };

    static esp_err_t handleWsRequest_(httpd_req_t* req);
    // Runs on the HTTPS server task (queued from loop()): session reconciliation + the periodic broadcast.
    // Keeping every access to sessions_ on that one task (handlers, this work item) avoids any locking.
    static void maintenanceWork_(void* arg);

    // Both return false if the connection should be closed (auth failure) - handleWsRequest_ maps that
    // to ESP_FAIL, which esp_http_server treats as "close this socket".
    bool handleFrame_(httpd_req_t* req, ClientSession& session, const uint8_t* data, size_t len);
    bool handleAuth_(httpd_req_t* req, ClientSession& session, JsonVariantConst request);
    void handleMessage_(httpd_req_t* req, ClientSession& session, JsonVariantConst request);
    void handleWriteSetting_(httpd_req_t* req, JsonVariantConst request);
    void handleClearErrors_(httpd_req_t* req, JsonVariantConst request);
    void handleGetHistory_(httpd_req_t* req, JsonVariantConst request);

    void buildStatePayload_(JsonDocument& doc) const;
    void addSettings_(JsonObject settings) const;
    void addSensors_(JsonObject sensors) const;
    void addActuators_(JsonObject actuators) const;
    void addErrors_(JsonObject errors) const;
    void addHistoryStats_(JsonObject history) const;
    static void addHistoryRecord_(JsonArray records, uint32_t cursor, const History::Record& record);

    void sendState_(httpd_req_t* req);
    void broadcastState_();
    void sendJson_(httpd_req_t* req, const JsonDocument& doc) const;
    esp_err_t sendJsonAsync_(int sockfd, const JsonDocument& doc) const;
    void startMdns_();
    void maintainSessions_(unsigned long now);
    void dropSession_(int sockfd);
    bool isEstablishedWebSocket_(int sockfd) const;

    ClientSession* findSession_(int sockfd);
    ClientSession* allocateSession_(int sockfd);
    void releaseSession_(int sockfd);
    bool tokenMatches_(const char* candidateHex) const;

    FarmState& farm_;
    HistoryStore& history_;
    httpd_handle_t server_ = nullptr;
    const char* hostname_ = nullptr;
    bool secretsMissing_ = false;
    bool mdnsStarted_ = false;
    unsigned long lastBroadcastAt_ = 0;
    unsigned long lastStartAttemptAt_ = 0;
    // Set when a maintenance work item is queued, cleared when it finishes: at most one is ever in flight, so a
    // stalled server task can't pile up queued broadcasts.
    volatile bool workPending_ = false;
    uint8_t authToken_[authTokenSize] = {0};
    bool authTokenConfigured_ = false;
    ClientSession sessions_[maxClientSessions];

    // Kept as long-lived members, not init()-local stack buffers: httpd_ssl_config_t's documented
    // "config doesn't have to stay valid after the call" only covers the top-level struct, not
    // (unambiguously) the PEM buffers it points to - not worth gambling a use-after-free on.
    char cert_[certBufferSize] = {0};
    char privateKey_[privateKeyBufferSize] = {0};
};

#endif //THEMOONFARM_NETWORKAPISERVER_H
