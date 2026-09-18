#include "net/NetworkApiServer.h"

#include <string.h>

#include "app/ErrorCodes.h"
#include "app/ErrorLog.h"
#include "app/SettingsWriter.h"
#include "domain/FarmController.h"

namespace {
constexpr unsigned long cleanupIntervalMs = 1000UL;
constexpr unsigned long stateBroadcastIntervalMs = 1000UL;
constexpr uint8_t errorTextBufferSize = 64U;
}

NetworkApiServer::NetworkApiServer(FarmState& farmState)
    : farm_(farmState) {
}

void NetworkApiServer::init() {
    socket_.onEvent(
        [this](
            AsyncWebSocket* server,
            AsyncWebSocketClient* client,
            const AwsEventType type,
            void* arg,
            uint8_t* data,
            const size_t len
        ) {
            handleEvent_(server, client, type, arg, data, len);
        }
    );
    server_.addHandler(&socket_);
    server_.begin();
}

void NetworkApiServer::loop() {
    const unsigned long now = millis();

    if (now - lastCleanupAt_ >= cleanupIntervalMs) {
        lastCleanupAt_ = now;
        socket_.cleanupClients();
    }

    expireStaleHandshakes_(now);

    if (now - lastBroadcastAt_ >= stateBroadcastIntervalMs) {
        lastBroadcastAt_ = now;
        if (socket_.count() > 0) {
            broadcastState_();
        }
    }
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
            if (allocateSession_(client->id()) == nullptr) {
                // No free session slot - reject rather than let an unbounded number of half-open
                // handshakes accumulate.
                client->close();
            }
            break;

        case WS_EVT_DISCONNECT:
            releaseSession_(client->id());
            break;

        case WS_EVT_DATA: {
            ClientSession* session = findSession_(client->id());
            if (session == nullptr) {
                client->close();
                break;
            }

            const AwsFrameInfo* info = static_cast<AwsFrameInfo*>(arg);
            const bool isCompleteFrame = info->final && info->index == 0 && info->len == len;

            if (!session->channel.established()) {
                if (isCompleteFrame && info->opcode == WS_TEXT) {
                    handleHello_(client, *session, data, len);
                }
                break;
            }

            if (!isCompleteFrame || info->opcode != WS_BINARY || len > maxIncomingCiphertextLen) {
                client->close();
                break;
            }

            char plaintext[plaintextInBufferSize];
            const size_t plaintextLen = session->channel.decrypt(data, len, plaintext, sizeof(plaintext));
            if (plaintextLen == 0) {
                // Bad tag (wrong/no key), replayed counter, or corrupt frame - none of these are worth
                // trying to recover from, drop the connection and make the client redo the handshake.
                client->close();
                break;
            }

            handleMessage_(client, *session, reinterpret_cast<const uint8_t*>(plaintext), plaintextLen);
            break;
        }

        default:
            break;
    }
}

void NetworkApiServer::handleHello_(
    AsyncWebSocketClient* client,
    ClientSession& session,
    const uint8_t* data,
    const size_t len
) {
    JsonDocument request;
    const DeserializationError parseError = deserializeJson(request, reinterpret_cast<const char*>(data), len);
    const char* type = parseError ? "" : (request["type"] | "");
    const char* clientNonceHex = parseError ? "" : (request["client_nonce"] | "");

    char serverNonceHex[SecureChannel::handshakeNonceHexSize + 1];
    const bool ok =
        !parseError &&
        strcmp(type, "hello") == 0 &&
        session.channel.beginHandshake(clientNonceHex, serverNonceHex, sizeof(serverNonceHex));

    if (!ok) {
        JsonDocument response;
        response["type"] = "error";
        response["message"] = "handshake_failed";
        String output;
        serializeJson(response, output);
        client->text(output);
        client->close();
        return;
    }

    JsonDocument ack;
    ack["type"] = "hello_ack";
    ack["server_nonce"] = serverNonceHex;
    String output;
    serializeJson(ack, output);
    client->text(output);

    sendState_(client, session);
}

void NetworkApiServer::handleMessage_(
    AsyncWebSocketClient* client,
    ClientSession& session,
    const uint8_t* data,
    const size_t len
) {
    JsonDocument request;
    const DeserializationError parseError = deserializeJson(request, reinterpret_cast<const char*>(data), len);
    if (parseError) {
        JsonDocument response;
        response["type"] = "error";
        response["message"] = "invalid_json";
        sendEncrypted_(client, session, response);
        return;
    }

    const char* type = request["type"] | "";

    if (strcmp(type, "ping") == 0) {
        JsonDocument response;
        response["type"] = "pong";
        sendEncrypted_(client, session, response);
        return;
    }

    if (strcmp(type, "write_setting") == 0) {
        handleWriteSetting_(client, session, request);
        return;
    }

    if (strcmp(type, "clear_errors") == 0) {
        handleClearErrors_(client, session, request);
        return;
    }

    JsonDocument response;
    response["type"] = "error";
    response["message"] = "unknown_type";
    sendEncrypted_(client, session, response);
}

void NetworkApiServer::handleWriteSetting_(
    AsyncWebSocketClient* client,
    ClientSession& session,
    const JsonVariantConst request
) {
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

    sendEncrypted_(client, session, response);
}

void NetworkApiServer::handleClearErrors_(
    AsyncWebSocketClient* client,
    ClientSession& session,
    const JsonVariantConst request
) {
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

    sendEncrypted_(client, session, response);
}

void NetworkApiServer::sendState_(AsyncWebSocketClient* client, ClientSession& session) {
    JsonDocument doc;
    buildStatePayload_(doc);
    sendEncrypted_(client, session, doc);
}

void NetworkApiServer::broadcastState_() {
    JsonDocument doc;
    buildStatePayload_(doc);

    for (AsyncWebSocketClient& client : socket_.getClients()) {
        if (client.status() != WS_CONNECTED) {
            continue;
        }
        ClientSession* session = findSession_(client.id());
        if (session == nullptr || !session->channel.established()) {
            continue;
        }
        sendEncrypted_(&client, *session, doc);
    }
}

void NetworkApiServer::sendEncrypted_(AsyncWebSocketClient* client, ClientSession& session, const JsonDocument& doc) {
    String plaintext;
    serializeJson(doc, plaintext);

    uint8_t ciphertext[ciphertextOutBufferSize];
    const size_t ciphertextLen = session.channel.encrypt(
        plaintext.c_str(), plaintext.length(), ciphertext, sizeof(ciphertext)
    );
    if (ciphertextLen == 0) {
        return;
    }

    client->binary(ciphertext, ciphertextLen);
}

void NetworkApiServer::expireStaleHandshakes_(const unsigned long now) {
    for (uint8_t i = 0; i < maxClientSessions; ++i) {
        ClientSession& session = sessions_[i];
        if (!session.inUse || session.channel.established()) {
            continue;
        }
        if (now - session.handshakeStartedAtMs >= handshakeTimeoutMs) {
            socket_.close(session.clientId);
            releaseSession_(session.clientId);
        }
    }
}

NetworkApiServer::ClientSession* NetworkApiServer::findSession_(const uint32_t clientId) {
    for (uint8_t i = 0; i < maxClientSessions; ++i) {
        if (sessions_[i].inUse && sessions_[i].clientId == clientId) {
            return &sessions_[i];
        }
    }
    return nullptr;
}

NetworkApiServer::ClientSession* NetworkApiServer::allocateSession_(const uint32_t clientId) {
    for (uint8_t i = 0; i < maxClientSessions; ++i) {
        if (!sessions_[i].inUse) {
            sessions_[i] = ClientSession{};
            sessions_[i].inUse = true;
            sessions_[i].clientId = clientId;
            sessions_[i].handshakeStartedAtMs = millis();
            return &sessions_[i];
        }
    }
    return nullptr;
}

void NetworkApiServer::releaseSession_(const uint32_t clientId) {
    for (uint8_t i = 0; i < maxClientSessions; ++i) {
        if (sessions_[i].inUse && sessions_[i].clientId == clientId) {
            sessions_[i] = ClientSession{};
            return;
        }
    }
}

void NetworkApiServer::buildStatePayload_(JsonDocument& doc) const {
    doc["type"] = "state";
    addSettings_(doc["settings"].to<JsonObject>());
    addSensors_(doc["sensors"].to<JsonObject>());
    addActuators_(doc["actuators"].to<JsonObject>());
    addErrors_(doc["errors"].to<JsonObject>());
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
        jsonEntry["last_seen_unix"] = entry.lastSeenAt;
        jsonEntry["text"] = textBuffer;
    }
}
