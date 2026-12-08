#include "web_server.h"
#include "profile_store.h"
#include "ds4_input.h"
#include "gyro_processor.h"
#include "remap_engine.h"
#include <array>
#include <WiFi.h>
#include <LittleFS.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>

namespace web_server {

namespace {

AsyncWebServer s_server(80);
AsyncWebSocket s_ws("/ws");
bool s_fsMounted = false;
bool s_running = false;
uint32_t s_lastWsMs = 0;

void sendJson(AsyncWebServerRequest* req, int code, const JsonDocument& doc) {
    String body;
    serializeJson(doc, body);
    req->send(code, "application/json", body);
}

void onWsEvent(AsyncWebSocket* server, AsyncWebSocketClient* client,
               AwsEventType type, void* arg, uint8_t* data, size_t len) {
    if (type == WS_EVT_CONNECT) {
        server->cleanupClients(2);
    }
}

void setupRoutes() {
    s_ws.onEvent(onWsEvent);
    s_server.addHandler(&s_ws);

    s_server.on("/api/config", HTTP_GET, [](AsyncWebServerRequest* req) {
        JsonDocument doc;
        profile_store::exportConfigJson(doc);
        sendJson(req, 200, doc);
    });

    s_server.on(
        "/api/config", HTTP_POST,
        [](AsyncWebServerRequest* req) {},
        nullptr,
        [](AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
            static String body;
            if (index == 0) body = "";
            body.concat(reinterpret_cast<const char*>(data), len);
            if (index + len == total) {
                JsonDocument doc;
                if (deserializeJson(doc, body) == DeserializationError::Ok &&
                    profile_store::importConfigJson(doc)) {
                    profile_store::save();
                    const auto& dev = profile_store::getDeviceConfig();
                    ds4_input::setLightbar(dev.lightbarR, dev.lightbarG, dev.lightbarB, dev.lightbarBrightness);
                    remap_engine::resetState();
                    req->send(200, "application/json", "{\"ok\":true}");
                } else {
                    req->send(400, "application/json", "{\"ok\":false,\"err\":\"invalid_json\"}");
                }
            }
        });

    s_server.on("/api/profile/select", HTTP_POST, [](AsyncWebServerRequest* req) {
        if (req->hasParam("id")) {
            uint8_t id = req->getParam("id")->value().toInt();
            if (profile_store::selectProfile(id)) {
                profile_store::save();
                remap_engine::resetState();
                req->send(200, "application/json", "{\"ok\":true}");
                return;
            }
        }
        req->send(400, "application/json", "{\"ok\":false}");
    });

    s_server.on("/api/profile/create", HTTP_POST, [](AsyncWebServerRequest* req) {
        const char* name = req->hasParam("name") ? req->getParam("name")->value().c_str() : "New Profile";
        int id = profile_store::createProfile(name);
        if (id >= 0) {
            profile_store::selectProfile(static_cast<uint8_t>(id));
            profile_store::save();
            JsonDocument doc;
            doc["ok"] = true;
            doc["id"] = id;
            sendJson(req, 200, doc);
        } else {
            req->send(400, "application/json", "{\"ok\":false,\"err\":\"max_profiles\"}");
        }
    });

    s_server.on("/api/profile/duplicate", HTTP_POST, [](AsyncWebServerRequest* req) {
        uint8_t id = req->hasParam("id") ? req->getParam("id")->value().toInt() : 0;
        const char* name = req->hasParam("name") ? req->getParam("name")->value().c_str() : nullptr;
        if (profile_store::duplicateProfile(id, name)) {
            profile_store::save();
            req->send(200, "application/json", "{\"ok\":true}");
        } else {
            req->send(400, "application/json", "{\"ok\":false}");
        }
    });

    s_server.on("/api/profile/rename", HTTP_POST, [](AsyncWebServerRequest* req) {
        if (req->hasParam("id") && req->hasParam("name")) {
            uint8_t id = req->getParam("id")->value().toInt();
            if (profile_store::renameProfile(id, req->getParam("name")->value().c_str())) {
                profile_store::save();
                req->send(200, "application/json", "{\"ok\":true}");
                return;
            }
        }
        req->send(400, "application/json", "{\"ok\":false}");
    });

    s_server.on("/api/profile/delete", HTTP_POST, [](AsyncWebServerRequest* req) {
        if (req->hasParam("id")) {
            uint8_t id = req->getParam("id")->value().toInt();
            if (profile_store::deleteProfile(id)) {
                profile_store::save();
                remap_engine::resetState();
                req->send(200, "application/json", "{\"ok\":true}");
                return;
            }
        }
        req->send(400, "application/json", "{\"ok\":false}");
    });

    s_server.on("/api/calibrate", HTTP_POST, [](AsyncWebServerRequest* req) {
        gyro_processor::startCalibration();
        req->send(200, "application/json", "{\"ok\":true}");
    });

    s_server.on("/api/recenter", HTTP_POST, [](AsyncWebServerRequest* req) {
        gyro_processor::recenter();
        req->send(200, "application/json", "{\"ok\":true}");
    });

    s_server.on("/api/factory-reset", HTTP_POST, [](AsyncWebServerRequest* req) {
        profile_store::factoryReset();
        remap_engine::resetState();
        req->send(200, "application/json", "{\"ok\":true}");
    });

    if (s_fsMounted) {
        s_server.serveStatic("/", LittleFS, "/").setDefaultFile("index.html");
    } else {
        s_server.on("/", HTTP_GET, [](AsyncWebServerRequest* req) {
            req->send(500, "text/plain", "LittleFS not mounted. Upload filesystem image.");
        });
    }
}

}  // namespace

bool initStorage() {
    s_fsMounted = LittleFS.begin(true);
    return s_fsMounted;
}

void start() {
    if (s_running) return;

    const auto& dev = profile_store::getDeviceConfig();
    if (dev.wifiStaMode && strlen(dev.staSsid) > 0) {
        WiFi.mode(WIFI_STA);
        WiFi.begin(dev.staSsid, dev.staPass);
        uint32_t t0 = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - t0 < 6000) {
            delay(100);
        }
        if (WiFi.status() != WL_CONNECTED) {
            WiFi.mode(WIFI_AP);
            WiFi.softAP(dev.apSsid, dev.apPass);
        }
    } else {
        WiFi.mode(WIFI_AP);
        WiFi.softAP(dev.apSsid, dev.apPass);
    }

    static bool routesConfigured = false;
    if (!routesConfigured) {
        setupRoutes();
        routesConfigured = true;
    }
    s_server.begin();
    s_running = true;
}

void stop() {
    if (!s_running) return;
    s_ws.closeAll();
    s_server.end();
    WiFi.softAPdisconnect(true);
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    s_running = false;
}

bool isRunning() { return s_running; }

String getIpString() {
    if (!s_running) return "OFF";
    if (WiFi.getMode() == WIFI_STA && WiFi.status() == WL_CONNECTED) {
        return WiFi.localIP().toString();
    }
    return WiFi.softAPIP().toString();
}

String getSsidString() {
    const auto& dev = profile_store::getDeviceConfig();
    if (WiFi.getMode() == WIFI_STA && WiFi.status() == WL_CONNECTED) {
        return String(dev.staSsid);
    }
    return String(dev.apSsid);
}

void broadcastTelemetry(const LiveTelemetry& t) {
    if (!s_running || s_ws.count() == 0) return;
    uint32_t now = millis();
    if (now - s_lastWsMs < 50) return;  // 20 Hz cap
    s_lastWsMs = now;

    JsonDocument doc;
    doc["ds4"] = t.ds4.connected;
    doc["ble"] = t.bleConnected;
    doc["hz"] = t.hidRateHz;
    doc["heap"] = t.freeHeap;
    doc["batMv"] = t.batteryMv;
    doc["batPct"] = t.batteryPct;
    doc["ds4Bat"] = t.ds4.battery;
    doc["cal"] = gyro_processor::isCalibrating();
    doc["calProg"] = gyro_processor::getCalibrationProgress();

    JsonArray g = doc["gyro"].to<JsonArray>();
    g.add(t.gyro.rawDegPerSec[0]);
    g.add(t.gyro.rawDegPerSec[1]);
    g.add(t.gyro.rawDegPerSec[2]);

    JsonArray gOut = doc["gOut"].to<JsonArray>();
    gOut.add(t.gyro.outX);
    gOut.add(t.gyro.outY);

    doc["lx"] = t.hid.x;
    doc["ly"] = t.hid.y;
    doc["rx"] = t.hid.z;
    doc["ry"] = t.hid.rz;
    doc["l2"] = t.hid.rx;
    doc["r2"] = t.hid.ry;
    doc["btn"] = t.hid.buttons;
    doc["hat"] = t.hid.hat;

    String msg;
    serializeJson(doc, msg);
    s_ws.textAll(msg);
}

}  // namespace web_server
