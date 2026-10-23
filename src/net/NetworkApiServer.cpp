#include "net/NetworkApiServer.h"

#include <string.h>
#include <ESPmDNS.h>

#include "app/ErrorCodes.h"
#include "app/ErrorLog.h"
#include "app/RuntimeSecrets.h"
#include "app/SettingsWriter.h"
#include "app/TimeZone.h"
#include "domain/FarmController.h"

namespace {
constexpr unsigned long stateBroadcastIntervalMs = 1000UL;
constexpr uint8_t errorTextBufferSize = 64U;
constexpr uint32_t defaultHistoryPageLimit = 40U;
constexpr uint32_t maxHistoryPageLimit = 64U;
// Upper bound on records examined (not returned) per get_history call, so a `since_unix` filter over a
// long stretch of older records can't keep the network task busy indefinitely - the client just continues
// from `next`.
constexpr uint32_t maxHistoryScanPerRequest = 400U;

const char* historyEventName(const uint8_t kind) {
    switch (static_cast<History::EventKind>(kind)) {
        case History::EventKind::Boot: return "boot";
        case History::EventKind::ErrorRaised: return "error_raised";
        case History::EventKind::ErrorCleared: return "error_cleared";
        case History::EventKind::TestingMode: return "testing_mode";
        case History::EventKind::WateringStarted: return "watering_started";
        case History::EventKind::WateringEnded: return "watering_ended";
        case History::EventKind::TempRange: return "temp_range";
        case History::EventKind::HumidityRange: return "humidity_range";
        case History::EventKind::Config: return "config";
        default: return "unknown";
    }
}

const char* fanLayoutName(const FanClimateLayout layout) {
    switch (layout) {
        case FanClimateLayout::IntakeOnly: return "intake";
        case FanClimateLayout::ExhaustOnly: return "exhaust";
        case FanClimateLayout::Both:
        default: return "both";
    }
}

bool hexDecode(const char* hex, uint8_t* out, const size_t outLen) {
    if (hex == nullptr || strlen(hex) != outLen * 2) {
        return false;
    }

    for (size_t i = 0; i < outLen; ++i) {
        int nibbles[2];
        for (uint8_t n = 0; n < 2; ++n) {
            const char c = hex[i * 2 + n];
            if (c >= '0' && c <= '9') {
                nibbles[n] = c - '0';
            } else if (c >= 'a' && c <= 'f') {
                nibbles[n] = c - 'a' + 10;
            } else if (c >= 'A' && c <= 'F') {
                nibbles[n] = c - 'A' + 10;
            } else {
                return false;
            }
        }
        out[i] = static_cast<uint8_t>((nibbles[0] << 4) | nibbles[1]);
    }
    return true;
}
}

NetworkApiServer::NetworkApiServer(FarmState& farmState, HistoryStore& historyStore)
    : farm_(farmState),
      history_(historyStore) {
}

void NetworkApiServer::init(const char* hostname) {
    hostname_ = hostname;
    lastStartAttemptAt_ = millis();
    if (server_ != nullptr) {
        // Already serving (Wi-Fi dropped and came back). Only make sure mDNS is up.
        startMdns_();
        return;
    }

    uint8_t token[authTokenSize];
    const bool tokenOk = RuntimeSecrets::loadNetworkApiAuthToken(token);
    const size_t certLen = RuntimeSecrets::loadNetworkApiCert(cert_, sizeof(cert_));
    const size_t keyLen = RuntimeSecrets::loadNetworkApiPrivateKey(privateKey_, sizeof(privateKey_));

    if (!tokenOk || certLen == 0 || keyLen == 0) {
        Serial.println(F("NETWORK API SECRETS NOT FOUND - WSS SERVER NOT STARTED"));
        secretsMissing_ = true;
        return;
    }

    memcpy(authToken_, token, authTokenSize);
    authTokenConfigured_ = true;

    httpd_ssl_config_t config = HTTPD_SSL_CONFIG_DEFAULT();
    config.httpd.max_open_sockets = maxClientSessions;
    // A client that vanishes without closing (app killed, laptop slept, Wi-Fi switched) leaves a half-open socket
    // that keeps its slot. Without purging, a few of those fill every slot and new connections are refused/hang.
    config.httpd.lru_purge_enable = true;
    // The server is a single task: one send to a dead peer blocks every other client for this long (default 5 s).
    config.httpd.send_wait_timeout = 2;
    // Keep the TLS handshake (software ECC, ~0.8 s of CPU) off the core running loop() (core 1): with the
    // default tskNO_AFFINITY the higher-priority server task starved farm control/UI for the whole handshake.
    config.httpd.core_id = 0;
    config.cacert_pem = reinterpret_cast<const uint8_t*>(cert_);
    config.cacert_len = certLen;
    config.prvtkey_pem = reinterpret_cast<const uint8_t*>(privateKey_);
    config.prvtkey_len = keyLen;

    if (httpd_ssl_start(&server_, &config) != ESP_OK) {
        Serial.println(F("NETWORK API WSS SERVER START FAILED"));
        server_ = nullptr;
        return;
    }

    httpd_uri_t wsUri = {};
    wsUri.uri = "/ws";
    wsUri.method = HTTP_GET;
    wsUri.handler = handleWsRequest_;
    wsUri.user_ctx = this;
    wsUri.is_websocket = true;
    httpd_register_uri_handler(server_, &wsUri);

    Serial.println(F("NETWORK API WSS SERVER STARTED"));
    startMdns_();
}

void NetworkApiServer::startMdns_() {
    if (mdnsStarted_ || hostname_ == nullptr) {
        return;
    }
    if (MDNS.begin(hostname_)) {
        MDNS.addService("wss", "tcp", 443);
        mdnsStarted_ = true;
        Serial.println(F("MDNS STARTED"));
    } else {
        Serial.println(F("MDNS START FAILED"));
    }
}

void NetworkApiServer::loop() {
    const unsigned long now = millis();

    if (server_ == nullptr) {
        // Start failed (e.g. low heap right after a reconnect): try again instead of staying dead until reboot.
        if (!secretsMissing_ && now - lastStartAttemptAt_ >= serverRetryIntervalMs) {
            init(hostname_);
        }
        return;
    }

    if (!workPending_ && now - lastBroadcastAt_ >= stateBroadcastIntervalMs) {
        lastBroadcastAt_ = now;
        workPending_ = true;
        if (httpd_queue_work(server_, maintenanceWork_, this) != ESP_OK) {
            workPending_ = false;
        }
    }
}

esp_err_t NetworkApiServer::handleWsRequest_(httpd_req_t* req) {
    NetworkApiServer* self = static_cast<NetworkApiServer*>(req->user_ctx);
    if (self == nullptr) {
        return ESP_FAIL;
    }

    const int sockfd = httpd_req_to_sockfd(req);

    if (req->method == HTTP_GET) {
        // Initial WS upgrade handshake - nothing to receive yet, just claim a fresh session slot. Always a *fresh*
        // one: the OS reuses socket numbers at once, and a leftover entry for the same fd (not yet reconciled)
        // used to hand the new client the previous client's `authenticated` flag, so its `auth` was answered
        // with `unknown_type` and it never received a state.
        return self->allocateSession_(sockfd) != nullptr ? ESP_OK : ESP_FAIL;
    }

    ClientSession* session = self->findSession_(sockfd);
    if (session == nullptr) {
        return ESP_FAIL;
    }

    httpd_ws_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.type = HTTPD_WS_TYPE_TEXT;
    esp_err_t result = httpd_ws_recv_frame(req, &frame, 0);
    if (result != ESP_OK) {
        return result;
    }

    if (frame.type == HTTPD_WS_TYPE_CLOSE) {
        self->releaseSession_(sockfd);
        return ESP_OK;
    }

    if (frame.type != HTTPD_WS_TYPE_TEXT || frame.len == 0 || frame.len >= maxIncomingFrameLen) {
        return ESP_FAIL;
    }

    uint8_t buffer[maxIncomingFrameLen];
    frame.payload = buffer;
    result = httpd_ws_recv_frame(req, &frame, sizeof(buffer) - 1);
    if (result != ESP_OK) {
        return result;
    }
    buffer[frame.len] = '\0';

    const bool keepOpen = self->handleFrame_(req, *session, buffer, frame.len);
    return keepOpen ? ESP_OK : ESP_FAIL;
}

void NetworkApiServer::maintenanceWork_(void* arg) {
    NetworkApiServer* self = static_cast<NetworkApiServer*>(arg);
    if (self != nullptr && self->server_ != nullptr) {
        self->maintainSessions_(millis());
        self->broadcastState_();
    }
    if (self != nullptr) {
        self->workPending_ = false;
    }
}

bool NetworkApiServer::handleFrame_(
    httpd_req_t* req,
    ClientSession& session,
    const uint8_t* data,
    const size_t len
) {
    JsonDocument request;
    const DeserializationError parseError = deserializeJson(request, reinterpret_cast<const char*>(data), len);

    if (!session.authenticated) {
        return handleAuth_(req, session, parseError ? JsonVariantConst() : request.as<JsonVariantConst>());
    }

    if (parseError) {
        JsonDocument response;
        response["type"] = "error";
        response["message"] = "invalid_json";
        sendJson_(req, response);
        return true;
    }

    handleMessage_(req, session, request);
    return true;
}

bool NetworkApiServer::handleAuth_(httpd_req_t* req, ClientSession& session, const JsonVariantConst request) {
    const char* type = request["type"] | "";
    const char* tokenHex = request["token"] | "";

    if (strcmp(type, "auth") == 0 && tokenMatches_(tokenHex)) {
        session.authenticated = true;
        sendState_(req);
        return true;
    }

    JsonDocument response;
    response["type"] = "error";
    response["message"] = "auth_failed";
    sendJson_(req, response);
    return false;
}

void NetworkApiServer::handleMessage_(httpd_req_t* req, ClientSession& session, const JsonVariantConst request) {
    (void) session;
    const char* type = request["type"] | "";

    if (strcmp(type, "ping") == 0) {
        JsonDocument response;
        response["type"] = "pong";
        sendJson_(req, response);
        return;
    }

    if (strcmp(type, "write_setting") == 0) {
        handleWriteSetting_(req, request);
        return;
    }

    if (strcmp(type, "clear_errors") == 0) {
        handleClearErrors_(req, request);
        return;
    }

    if (strcmp(type, "get_history") == 0) {
        handleGetHistory_(req, request);
        return;
    }

    JsonDocument response;
    response["type"] = "error";
    response["message"] = "unknown_type";
    sendJson_(req, response);
}

void NetworkApiServer::handleWriteSetting_(httpd_req_t* req, const JsonVariantConst request) {
    JsonDocument response;
    response["type"] = "write_setting_result";

    const char* key = request["key"] | "";
    const JsonVariantConst value = request["value"];

    if (key[0] == '\0' || value.isNull()) {
        response["ok"] = false;
        response["error"] = "invalid_write_syntax";
    } else {
        const String valueStr = value.as<String>();
        if (applySettingByKeyValue(farm_, key, valueStr.c_str())) {
            response["ok"] = true;
        } else {
            response["ok"] = false;
            response["error"] = "invalid_setting_or_value";
        }
    }

    sendJson_(req, response);
}

void NetworkApiServer::handleClearErrors_(httpd_req_t* req, const JsonVariantConst request) {
    JsonDocument response;
    response["type"] = "clear_errors_result";

    const char* action = request["action"] | "";

    if (strcmp(action, "all") == 0) {
        clearAllErrors(farm_.errorLog);
        response["ok"] = true;
    } else if (strcmp(action, "present") == 0) {
        for (uint8_t i = 0; i < farm_.errorLog.count; ++i) {
            farm_.errorLog.entries[i].present = false;
        }
        response["ok"] = true;
    } else if (strcmp(action, "code") == 0) {
        const uint8_t numericCode = request["code"] | 0;
        const ErrorCode code = static_cast<ErrorCode>(numericCode);

        if (!isValidErrorCode(code)) {
            response["ok"] = false;
            response["error"] = "invalid_error_code";
        } else if (!setErrorPresentByCode(farm_.errorLog, code, false)) {
            response["ok"] = false;
            response["error"] = "error_code_not_found";
        } else {
            response["ok"] = true;
        }
    } else {
        response["ok"] = false;
        response["error"] = "unknown_action";
    }

    sendJson_(req, response);
}

void NetworkApiServer::handleGetHistory_(httpd_req_t* req, const JsonVariantConst request) {
    JsonDocument response;
    response["type"] = "history";

    if (!history_.ready()) {
        response["ok"] = false;
        response["error"] = "history_unavailable";
        sendJson_(req, response);
        return;
    }

    const uint32_t since = TimeZone::utcToLocal(request["since_unix"] | 0U);
    uint32_t cursor = request["from"] | 0U;
    uint32_t limit = request["limit"] | defaultHistoryPageLimit;
    if (limit == 0 || limit > maxHistoryPageLimit) {
        limit = limit == 0 ? defaultHistoryPageLimit : maxHistoryPageLimit;
    }
    if (request["from"].isNull() && since != 0) {
        cursor = history_.cursorSince(since);
    }

    JsonArray records = response["records"].to<JsonArray>();
    uint32_t returned = 0;
    uint32_t scanned = 0;
    History::Record record;
    while (returned < limit && scanned < maxHistoryScanPerRequest) {
        uint32_t recordCursor = 0;
        if (!history_.read(cursor, record, &recordCursor)) {
            break;
        }
        scanned++;
        if (since != 0 && History::recordTimestamp(record) < since) {
            continue;
        }
        addHistoryRecord_(records, recordCursor, record);
        returned++;
    }

    uint32_t peekCursor = cursor;
    History::Record peekRecord;
    response["ok"] = true;
    response["next"] = cursor;
    response["more"] = history_.read(peekCursor, peekRecord);
    sendJson_(req, response);
}

void NetworkApiServer::addHistoryRecord_(JsonArray records, const uint32_t cursor, const History::Record& record) {
    JsonObject entry = records.add<JsonObject>();
    entry["c"] = cursor;
    entry["t"] = TimeZone::localToUtc(History::recordTimestamp(record));

    if (History::recordType(record) == History::RecordType::Sample) {
        const History::SampleRecord& sample = record.sample;
        entry["k"] = "s";
        entry["f"] = sample.flags;
        entry["it"] = sample.intakeTempX10;
        entry["ih"] = sample.intakeHumX10;
        entry["pt"] = sample.plantTempX10;
        entry["ph"] = sample.plantHumX10;
        entry["sr"] = sample.soilRaw;
        entry["id"] = sample.intakeDuty;
        entry["ed"] = sample.exhaustDuty;
        entry["ir"] = sample.intakeRpm;
        entry["er"] = sample.exhaustRpm;
        return;
    }

    const History::EventRecord& event = record.event;
    entry["k"] = "e";
    entry["e"] = historyEventName(event.kind);
    switch (static_cast<History::EventKind>(event.kind)) {
        case History::EventKind::Boot:
            entry["a"] = event.data[0];
            entry["m"] = static_cast<uint16_t>(event.data[1] | (event.data[2] << 8));
            break;
        case History::EventKind::TempRange:
        case History::EventKind::HumidityRange:
            entry["a"] = event.data[0];
            entry["v"] = static_cast<int16_t>(event.data[1] | (event.data[2] << 8));
            break;
        case History::EventKind::Config: {
            JsonArray config = entry["cfg"].to<JsonArray>();
            for (uint8_t i = 0; i < 7; ++i) {
                config.add(event.data[i]);
            }
            break;
        }
        case History::EventKind::WateringEnded:
            break;
        default:
            entry["a"] = event.data[0];
            break;
    }
}

void NetworkApiServer::sendState_(httpd_req_t* req) {
    JsonDocument doc;
    buildStatePayload_(doc);
    sendJson_(req, doc);
}

void NetworkApiServer::broadcastState_() {
    bool anyAuthenticated = false;
    for (uint8_t i = 0; i < maxClientSessions; ++i) {
        anyAuthenticated = anyAuthenticated || (sessions_[i].inUse && sessions_[i].authenticated);
    }
    if (!anyAuthenticated) {
        return;
    }

    JsonDocument doc;
    buildStatePayload_(doc);

    for (uint8_t i = 0; i < maxClientSessions; ++i) {
        const ClientSession& session = sessions_[i];
        if (!session.inUse || !session.authenticated) {
            continue;
        }
        if (!isEstablishedWebSocket_(session.sockfd)) {
            // Stale entry: its client closed and the OS already gave the fd to a new connection that has not
            // finished its WebSocket upgrade. Sending to it would inject a frame into that handshake.
            releaseSession_(session.sockfd);
            continue;
        }
        if (sendJsonAsync_(session.sockfd, doc) != ESP_OK) {
            // Send failed or timed out: the peer is gone (or hopelessly stalled). Stop broadcasting to it (it would
            // cost a send timeout every second) but do NOT trigger_close the fd: the client has usually closed
            // already and the OS hands the same fd number to the very next connection, which a late close would
            // then kill. httpd/LRU purge reclaims the dead socket itself.
            releaseSession_(session.sockfd);
        }
    }
}

void NetworkApiServer::sendJson_(httpd_req_t* req, const JsonDocument& doc) const {
    String output;
    serializeJson(doc, output);

    httpd_ws_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.type = HTTPD_WS_TYPE_TEXT;
    frame.payload = reinterpret_cast<uint8_t*>(const_cast<char*>(output.c_str()));
    frame.len = output.length();
    httpd_ws_send_frame(req, &frame);
}

esp_err_t NetworkApiServer::sendJsonAsync_(const int sockfd, const JsonDocument& doc) const {
    String output;
    serializeJson(doc, output);

    httpd_ws_frame_t frame;
    memset(&frame, 0, sizeof(frame));
    frame.type = HTTPD_WS_TYPE_TEXT;
    frame.payload = reinterpret_cast<uint8_t*>(const_cast<char*>(output.c_str()));
    frame.len = output.length();
    return httpd_ws_send_frame_async(server_, sockfd, &frame);
}

void NetworkApiServer::maintainSessions_(const unsigned long now) {
    size_t fdCount = maxClientSessions;
    int fds[maxClientSessions];
    if (httpd_get_client_list(server_, &fdCount, fds) != ESP_OK) {
        fdCount = 0;
    }

    for (uint8_t i = 0; i < maxClientSessions; ++i) {
        ClientSession& session = sessions_[i];
        if (!session.inUse) {
            continue;
        }

        bool stillOpen = false;
        for (size_t j = 0; j < fdCount; ++j) {
            if (fds[j] == session.sockfd) {
                stillOpen = true;
                break;
            }
        }

        if (!stillOpen || !isEstablishedWebSocket_(session.sockfd)) {
            session = ClientSession{};
            continue;
        }

        if (!session.authenticated && now - session.connectedAtMs >= authTimeoutMs) {
            dropSession_(session.sockfd);
        }
    }
}

NetworkApiServer::ClientSession* NetworkApiServer::findSession_(const int sockfd) {
    for (uint8_t i = 0; i < maxClientSessions; ++i) {
        if (sessions_[i].inUse && sessions_[i].sockfd == sockfd) {
            return &sessions_[i];
        }
    }
    return nullptr;
}

NetworkApiServer::ClientSession* NetworkApiServer::allocateSession_(const int sockfd) {
    // Any entry still carrying this fd belongs to a connection that is gone: forget it.
    releaseSession_(sockfd);

    ClientSession* slot = nullptr;
    for (uint8_t i = 0; i < maxClientSessions; ++i) {
        if (!sessions_[i].inUse) {
            slot = &sessions_[i];
            break;
        }
    }

    if (slot == nullptr) {
        // Table full (typically half-open ghosts of clients that vanished): evict the oldest one rather than
        // refusing the new, live client. Unauthenticated entries go first.
        const unsigned long now = millis();
        unsigned long bestScore = 0;
        for (uint8_t i = 0; i < maxClientSessions; ++i) {
            const unsigned long age = now - sessions_[i].connectedAtMs;
            const unsigned long score = age + (sessions_[i].authenticated ? 0UL : 0x40000000UL);
            if (slot == nullptr || score > bestScore) {
                slot = &sessions_[i];
                bestScore = score;
            }
        }
        httpd_sess_trigger_close(server_, slot->sockfd);
    }

    *slot = ClientSession{};
    slot->inUse = true;
    slot->sockfd = sockfd;
    slot->connectedAtMs = millis();
    return slot;
}

bool NetworkApiServer::isEstablishedWebSocket_(const int sockfd) const {
    return httpd_ws_get_fd_info(server_, sockfd) == HTTPD_WS_CLIENT_WEBSOCKET;
}

void NetworkApiServer::dropSession_(const int sockfd) {
    httpd_sess_trigger_close(server_, sockfd);
    releaseSession_(sockfd);
}

void NetworkApiServer::releaseSession_(const int sockfd) {
    for (uint8_t i = 0; i < maxClientSessions; ++i) {
        if (sessions_[i].inUse && sessions_[i].sockfd == sockfd) {
            sessions_[i] = ClientSession{};
            return;
        }
    }
}

bool NetworkApiServer::tokenMatches_(const char* candidateHex) const {
    if (!authTokenConfigured_) {
        return false;
    }

    uint8_t candidate[authTokenSize];
    if (!hexDecode(candidateHex, candidate, authTokenSize)) {
        return false;
    }

    // Constant-time compare - the token is still a secret even though the channel itself is now
    // TLS-encrypted; no reason to leak timing information about how many leading bytes matched.
    uint8_t diff = 0;
    for (uint8_t i = 0; i < authTokenSize; ++i) {
        diff |= candidate[i] ^ authToken_[i];
    }
    return diff == 0;
}

void NetworkApiServer::buildStatePayload_(JsonDocument& doc) const {
    doc["type"] = "state";
    // Tells clients that timestamps are real UTC; firmware before this field shifted them by +3 h (local time).
    doc["clock"]["epoch"] = "utc";
    addSettings_(doc["settings"].to<JsonObject>());
    addSensors_(doc["sensors"].to<JsonObject>());
    addActuators_(doc["actuators"].to<JsonObject>());
    addErrors_(doc["errors"].to<JsonObject>());
    addHistoryStats_(doc["history"].to<JsonObject>());
}

void NetworkApiServer::addSettings_(const JsonObject settings) const {
    JsonObject light = settings["light"].to<JsonObject>();
    light["start_min"] = farm_.lightSchedule.startMinuteOfDay;
    light["end_min"] = farm_.lightSchedule.endMinuteOfDay;

    JsonObject humidity = settings["humidity"].to<JsonObject>();
    humidity["ctrl"] = farm_.climateTargets.humidityControlEnabled;
    humidity["min"] = farm_.climateTargets.humidityMinPercent;
    humidity["max"] = farm_.climateTargets.humidityMaxPercent;

    JsonObject temperature = settings["temperature"].to<JsonObject>();
    temperature["ctrl"] = farm_.climateTargets.temperatureControlEnabled;
    temperature["min_c"] = farm_.climateTargets.temperatureMinC;
    temperature["max_c"] = farm_.climateTargets.temperatureMaxC;

    JsonObject watering = settings["watering"].to<JsonObject>();
    watering["enabled"] = farm_.watering.enabled;
    watering["interval_min"] = farm_.watering.intervalMinutes;
    watering["duration_s"] = farm_.watering.durationSeconds;

    JsonObject soil = settings["soil"].to<JsonObject>();
    soil["interval_s"] = farm_.soilMoistureSettings.pollIntervalSeconds;
    soil["threshold_raw"] = farm_.soilMoistureSettings.dryThresholdRaw;
    soil["delay_s"] = farm_.soilMoistureSettings.dryTriggerDelaySeconds;

    JsonObject manualFan = settings["manual_fan"].to<JsonObject>();
    manualFan["intake_duty"] = farm_.manualFan.intakeDuty;
    manualFan["exhaust_duty"] = farm_.manualFan.exhaustDuty;

    JsonObject fan = settings["fan"].to<JsonObject>();
    fan["climate_fans"] = fanLayoutName(farm_.fanControl.climateFans);
}

void NetworkApiServer::addSensors_(const JsonObject sensors) const {
    JsonObject intake = sensors["intake"].to<JsonObject>();
    intake["valid"] = farm_.intakeClimate.isValid;
    intake["temp_c"] = serialized(String(farm_.intakeClimate.temperature, 2));
    intake["humidity_pct"] = serialized(String(farm_.intakeClimate.humidity, 2));
    intake["last_read_ms"] = farm_.intakeClimate.lastReadAt;
    intake["last_ok_ms"] = farm_.intakeClimate.lastSuccessfulReadAt;

    JsonObject plant = sensors["plant"].to<JsonObject>();
    plant["valid"] = farm_.plantClimate.isValid;
    plant["temp_c"] = serialized(String(farm_.plantClimate.temperature, 2));
    plant["humidity_pct"] = serialized(String(farm_.plantClimate.humidity, 2));
    plant["last_read_ms"] = farm_.plantClimate.lastReadAt;
    plant["last_ok_ms"] = farm_.plantClimate.lastSuccessfulReadAt;
    plant["temp_range"] = farm_.plantRange.temperature;
    plant["humidity_range"] = farm_.plantRange.humidity;

    JsonObject soil = sensors["soil"].to<JsonObject>();
    soil["valid"] = farm_.soilMoisture.isValid;
    soil["raw"] = farm_.soilMoisture.raw;
    soil["moisture_pct"] = serialized(String(farm_.soilMoisture.moisturePercent, 2));
    soil["last_read_ms"] = farm_.soilMoisture.lastReadAt;
    soil["last_ok_ms"] = farm_.soilMoisture.lastSuccessfulReadAt;
}

void NetworkApiServer::addActuators_(const JsonObject actuators) const {
    actuators["testing_mode"] = farm_.testingControl.modeEnabled;

    JsonObject relay = actuators["relay"].to<JsonObject>();
    JsonObject relayTarget = relay["target"].to<JsonObject>();
    relayTarget["pump"] = farm_.relays.pumpEnabled;
    relayTarget["humidifier"] = farm_.relays.humidifierEnabled;
    relayTarget["lamp"] = farm_.relays.lampEnabled;

    const RelayState activeRelaysNow = FarmController::activeRelays(farm_);
    JsonObject relayActive = relay["active"].to<JsonObject>();
    relayActive["pump"] = activeRelaysNow.pumpEnabled;
    relayActive["humidifier"] = activeRelaysNow.humidifierEnabled;
    relayActive["lamp"] = activeRelaysNow.lampEnabled;

    JsonObject fan = actuators["fan"].to<JsonObject>();
    JsonObject fanTarget = fan["target"].to<JsonObject>();
    fanTarget["intake_duty"] = farm_.fanStatus.intakeDuty;
    fanTarget["exhaust_duty"] = farm_.fanStatus.exhaustDuty;

    JsonObject fanActive = fan["active"].to<JsonObject>();
    fanActive["intake_duty"] = FarmController::activeIntakeDuty(farm_);
    fanActive["exhaust_duty"] = FarmController::activeExhaustDuty(farm_);

    JsonObject fanRpm = fan["rpm"].to<JsonObject>();
    fanRpm["intake"] = farm_.fanStatus.intakeRpm;
    fanRpm["exhaust"] = farm_.fanStatus.exhaustRpm;
}

void NetworkApiServer::addErrors_(const JsonObject errors) const {
    errors["count"] = farm_.errorLog.count;
    JsonArray entries = errors["entries"].to<JsonArray>();

    for (uint8_t index = 0; index < farm_.errorLog.count; index++) {
        const ErrorLogState::Entry& entry = farm_.errorLog.entries[index];
        char textBuffer[errorTextBufferSize]{};
        errorCodeToText(entry.code, textBuffer, sizeof(textBuffer));

        JsonObject jsonEntry = entries.add<JsonObject>();
        jsonEntry["code"] = static_cast<uint8_t>(entry.code);
        jsonEntry["present"] = entry.present;
        jsonEntry["last_seen_unix"] = TimeZone::localToUtc(entry.lastSeenAt);
        jsonEntry["text"] = textBuffer;
    }
}

void NetworkApiServer::addHistoryStats_(const JsonObject history) const {
    history["ready"] = history_.ready();
    if (!history_.ready()) {
        return;
    }

    const HistoryStore::Stats stats = history_.stats();
    history["records"] = stats.records;
    history["capacity"] = stats.capacity;
    history["oldest_unix"] = TimeZone::localToUtc(stats.oldestTimestamp);
    history["next"] = stats.nextCursor;
}
