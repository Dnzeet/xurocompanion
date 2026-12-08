#include "profile_store.h"
#include "ds4_input.h"
#include <Preferences.h>
#include <cstring>

namespace profile_store {

namespace {

constexpr const char* NVS_NAMESPACE = "ds4bridge";
constexpr const char* NVS_KEY_JSON = "cfg_v1";

Preferences s_prefs;
DeviceConfig s_device;
ProfileConfig s_profiles[MAX_PROFILES];
uint8_t s_profileCount = 0;

const char* gyroModeToStr(GyroMode m) {
    switch (m) {
        case GyroMode::RIGHT_STICK: return "right_stick";
        case GyroMode::LEFT_STICK:  return "left_stick";
        case GyroMode::STEERING:    return "steering";
        default:                    return "off";
    }
}

GyroMode strToGyroMode(const char* s) {
    if (!s) return GyroMode::OFF;
    if (strcmp(s, "right_stick") == 0) return GyroMode::RIGHT_STICK;
    if (strcmp(s, "left_stick") == 0)  return GyroMode::LEFT_STICK;
    if (strcmp(s, "steering") == 0)    return GyroMode::STEERING;
    return GyroMode::OFF;
}

const char* remapModeToStr(RemapMode m) {
    switch (m) {
        case RemapMode::DISABLED: return "disabled";
        case RemapMode::TOGGLE:   return "toggle";
        case RemapMode::TURBO:    return "turbo";
        default:                  return "normal";
    }
}

RemapMode strToRemapMode(const char* s) {
    if (!s) return RemapMode::NORMAL;
    if (strcmp(s, "disabled") == 0) return RemapMode::DISABLED;
    if (strcmp(s, "toggle") == 0)   return RemapMode::TOGGLE;
    if (strcmp(s, "turbo") == 0)    return RemapMode::TURBO;
    return RemapMode::NORMAL;
}

const char* themeToStr(UiTheme t) {
    switch (t) {
        case UiTheme::AMOLED_MONO: return "amoled";
        case UiTheme::SKY_LIGHT:   return "sky";
        default:                   return "default";
    }
}

UiTheme strToTheme(const char* s) {
    if (!s) return UiTheme::DEFAULT_DARK;
    if (strcmp(s, "amoled") == 0) return UiTheme::AMOLED_MONO;
    if (strcmp(s, "sky") == 0)    return UiTheme::SKY_LIGHT;
    return UiTheme::DEFAULT_DARK;
}

const char* touchModeToStr(TouchpadMode m) {
    switch (m) {
        case TouchpadMode::BUTTON:      return "button";
        case TouchpadMode::RIGHT_STICK: return "right_stick";
        case TouchpadMode::LEFT_STICK:  return "left_stick";
        default:                        return "disabled";
    }
}

TouchpadMode strToTouchMode(const char* s) {
    if (!s) return TouchpadMode::BUTTON;
    if (strcmp(s, "disabled") == 0)    return TouchpadMode::DISABLED;
    if (strcmp(s, "right_stick") == 0) return TouchpadMode::RIGHT_STICK;
    if (strcmp(s, "left_stick") == 0)  return TouchpadMode::LEFT_STICK;
    return TouchpadMode::BUTTON;
}

void loadDefaults() {
    s_device = DeviceConfig{};
    s_profileCount = 3;

    // Profile 0: FPS Aim (Gyro -> Right Stick while L2 held)
    s_profiles[0] = ProfileConfig{};
    s_profiles[0].id = 0;
    strlcpy(s_profiles[0].name, "FPS Aim", sizeof(s_profiles[0].name));
    s_profiles[0].gyro.mode = GyroMode::RIGHT_STICK;
    s_profiles[0].gyro.activationButton = Ds4Button::L2_DIG;

    // Profile 1: Racing Tilt (Gyro -> Steering)
    s_profiles[1] = ProfileConfig{};
    s_profiles[1].id = 1;
    strlcpy(s_profiles[1].name, "Racing Tilt", sizeof(s_profiles[1].name));
    s_profiles[1].gyro.mode = GyroMode::STEERING;
    s_profiles[1].gyro.activationButton = Ds4Button::NONE;
    s_profiles[1].gyro.sensX = 1.2f;

    // Profile 2: Standard Passthrough
    s_profiles[2] = ProfileConfig{};
    s_profiles[2].id = 2;
    strlcpy(s_profiles[2].name, "Passthrough", sizeof(s_profiles[2].name));
    s_profiles[2].gyro.mode = GyroMode::OFF;
}

uint8_t nextFreeId() {
    for (uint8_t id = 0; id < 32; ++id) {
        if (!getProfileById(id)) return id;
    }
    return s_profileCount;
}

}  // namespace

void init() {
    s_prefs.begin(NVS_NAMESPACE, false);
    String raw = s_prefs.getString(NVS_KEY_JSON, "");
    if (raw.length() > 0) {
        JsonDocument doc;
        if (deserializeJson(doc, raw) == DeserializationError::Ok && importConfigJson(doc)) {
            return;
        }
    }
    loadDefaults();
    save();
}

DeviceConfig& getDeviceConfig() { return s_device; }
uint8_t getProfileCount() { return s_profileCount; }

ProfileConfig& getActiveProfile() {
    ProfileConfig* p = getProfileById(s_device.activeProfile);
    if (p) return *p;
    return s_profiles[0];
}

ProfileConfig* getProfileById(uint8_t id) {
    for (uint8_t i = 0; i < s_profileCount; ++i) {
        if (s_profiles[i].id == id) return &s_profiles[i];
    }
    return nullptr;
}

ProfileConfig* getProfileByIndex(uint8_t index) {
    if (index >= s_profileCount) return nullptr;
    return &s_profiles[index];
}

bool selectProfile(uint8_t id) {
    if (!getProfileById(id)) return false;
    s_device.activeProfile = id;
    return true;
}

int createProfile(const char* name) {
    if (s_profileCount >= MAX_PROFILES) return -1;
    ProfileConfig& p = s_profiles[s_profileCount];
    p = ProfileConfig{};
    p.id = nextFreeId();
    strlcpy(p.name, name && name[0] ? name : "Profile", sizeof(p.name));
    s_profileCount++;
    return p.id;
}

bool duplicateProfile(uint8_t srcId, const char* newName) {
    if (s_profileCount >= MAX_PROFILES) return false;
    ProfileConfig* src = getProfileById(srcId);
    if (!src) return false;
    ProfileConfig& dst = s_profiles[s_profileCount];
    dst = *src;
    dst.id = nextFreeId();
    if (newName && newName[0]) {
        strlcpy(dst.name, newName, sizeof(dst.name));
    } else {
        snprintf(dst.name, sizeof(dst.name), "%.18s Copy", src->name);
    }
    s_profileCount++;
    return true;
}

bool renameProfile(uint8_t id, const char* newName) {
    ProfileConfig* p = getProfileById(id);
    if (!p || !newName || !newName[0]) return false;
    strlcpy(p->name, newName, sizeof(p->name));
    return true;
}

bool deleteProfile(uint8_t id) {
    if (s_profileCount <= 1) return false;
    for (uint8_t i = 0; i < s_profileCount; ++i) {
        if (s_profiles[i].id == id) {
            for (uint8_t j = i; j + 1 < s_profileCount; ++j) {
                s_profiles[j] = s_profiles[j + 1];
            }
            s_profileCount--;
            if (s_device.activeProfile == id) {
                s_device.activeProfile = s_profiles[0].id;
            }
            return true;
        }
    }
    return false;
}

void save() {
    JsonDocument doc;
    exportConfigJson(doc);
    String out;
    serializeJson(doc, out);
    s_prefs.putString(NVS_KEY_JSON, out);
}

void factoryReset() {
    s_prefs.clear();
    loadDefaults();
    save();
}

void profileToJson(const ProfileConfig& p, JsonObject obj) {
    obj["id"] = p.id;
    obj["name"] = p.name;

    JsonObject g = obj["gyro"].to<JsonObject>();
    g["mode"] = gyroModeToStr(p.gyro.mode);
    g["axisX"] = p.gyro.axisX;
    g["axisY"] = p.gyro.axisY;
    JsonObject sens = g["sensitivity"].to<JsonObject>();
    sens["x"] = p.gyro.sensX;
    sens["y"] = p.gyro.sensY;
    sens["z"] = p.gyro.sensZ;
    JsonObject inv = g["invert"].to<JsonObject>();
    inv["x"] = p.gyro.invertX;
    inv["y"] = p.gyro.invertY;
    inv["z"] = p.gyro.invertZ;
    g["deadzone"] = p.gyro.deadzone;
    g["smoothing"] = p.gyro.smoothing;
    g["curve"] = p.gyro.curve;
    g["activationButton"] = ds4_input::buttonToName(p.gyro.activationButton);
    g["recenterButton"] = ds4_input::buttonToName(p.gyro.recenterButton);
    JsonArray cal = g["calOffset"].to<JsonArray>();
    cal.add(p.gyro.calOffset[0]);
    cal.add(p.gyro.calOffset[1]);
    cal.add(p.gyro.calOffset[2]);

    JsonObject st = obj["sticks"].to<JsonObject>();
    st["leftDeadzone"] = p.leftStickDeadzone;
    st["rightDeadzone"] = p.rightStickDeadzone;

    JsonObject tp = obj["touchpad"].to<JsonObject>();
    tp["mode"] = touchModeToStr(p.touchpadMode);
    tp["clickButton"] = p.touchpadButton;

    JsonArray rem = obj["remaps"].to<JsonArray>();
    for (uint8_t i = 0; i < p.remapCount && i < MAX_REMAP_RULES; ++i) {
        JsonObject r = rem.add<JsonObject>();
        r["src"] = ds4_input::buttonToName(p.remaps[i].src);
        r["dst"] = p.remaps[i].dstButton;
        r["mode"] = remapModeToStr(p.remaps[i].mode);
        r["turboHz"] = p.remaps[i].turboHz;
    }
}

bool jsonToProfile(JsonObjectConst obj, ProfileConfig& p) {
    if (obj["name"].is<const char*>()) {
        strlcpy(p.name, obj["name"].as<const char*>(), sizeof(p.name));
    }
    if (obj["gyro"].is<JsonObjectConst>()) {
        JsonObjectConst g = obj["gyro"];
        if (g["mode"].is<const char*>()) p.gyro.mode = strToGyroMode(g["mode"]);
        if (g["axisX"].is<int>()) p.gyro.axisX = g["axisX"];
        if (g["axisY"].is<int>()) p.gyro.axisY = g["axisY"];
        if (g["sensitivity"].is<JsonObjectConst>()) {
            p.gyro.sensX = g["sensitivity"]["x"] | p.gyro.sensX;
            p.gyro.sensY = g["sensitivity"]["y"] | p.gyro.sensY;
            p.gyro.sensZ = g["sensitivity"]["z"] | p.gyro.sensZ;
        }
        if (g["invert"].is<JsonObjectConst>()) {
            p.gyro.invertX = g["invert"]["x"] | p.gyro.invertX;
            p.gyro.invertY = g["invert"]["y"] | p.gyro.invertY;
            p.gyro.invertZ = g["invert"]["z"] | p.gyro.invertZ;
        }
        p.gyro.deadzone = g["deadzone"] | p.gyro.deadzone;
        p.gyro.smoothing = g["smoothing"] | p.gyro.smoothing;
        p.gyro.curve = g["curve"] | p.gyro.curve;
        if (g["activationButton"].is<const char*>()) {
            p.gyro.activationButton = ds4_input::nameToButton(g["activationButton"]);
        }
        if (g["recenterButton"].is<const char*>()) {
            p.gyro.recenterButton = ds4_input::nameToButton(g["recenterButton"]);
        }
        if (g["calOffset"].is<JsonArrayConst>() && g["calOffset"].size() >= 3) {
            p.gyro.calOffset[0] = g["calOffset"][0];
            p.gyro.calOffset[1] = g["calOffset"][1];
            p.gyro.calOffset[2] = g["calOffset"][2];
        }
    }
    if (obj["sticks"].is<JsonObjectConst>()) {
        p.leftStickDeadzone = obj["sticks"]["leftDeadzone"] | p.leftStickDeadzone;
        p.rightStickDeadzone = obj["sticks"]["rightDeadzone"] | p.rightStickDeadzone;
    }
    if (obj["touchpad"].is<JsonObjectConst>()) {
        if (obj["touchpad"]["mode"].is<const char*>()) {
            p.touchpadMode = strToTouchMode(obj["touchpad"]["mode"]);
        }
        p.touchpadButton = obj["touchpad"]["clickButton"] | p.touchpadButton;
    }
    if (obj["remaps"].is<JsonArrayConst>()) {
        p.remapCount = 0;
        for (JsonObjectConst r : obj["remaps"].as<JsonArrayConst>()) {
            if (p.remapCount >= MAX_REMAP_RULES) break;
            RemapRule& rule = p.remaps[p.remapCount++];
            rule.src = ds4_input::nameToButton(r["src"] | "NONE");
            rule.dstButton = r["dst"] | 0;
            rule.mode = strToRemapMode(r["mode"] | "normal");
            rule.turboHz = r["turboHz"] | 12;
        }
    }
    return true;
}

void exportConfigJson(JsonDocument& doc) {
    doc["schemaVersion"] = s_device.schemaVersion;

    JsonObject dev = doc["device"].to<JsonObject>();
    dev["activeProfile"] = s_device.activeProfile;
    JsonObject lb = dev["lightbar"].to<JsonObject>();
    lb["r"] = s_device.lightbarR;
    lb["g"] = s_device.lightbarG;
    lb["b"] = s_device.lightbarB;
    lb["brightness"] = s_device.lightbarBrightness;
    JsonObject disp = dev["display"].to<JsonObject>();
    disp["brightness"] = s_device.displayBrightness;
    disp["theme"] = themeToStr(s_device.theme);
    JsonObject wf = dev["wifi"].to<JsonObject>();
    wf["mode"] = s_device.wifiStaMode ? "sta" : "ap";
    wf["apSsid"] = s_device.apSsid;
    wf["apPass"] = s_device.apPass;
    wf["staSsid"] = s_device.staSsid;
    wf["staPass"] = s_device.staPass;

    JsonArray arr = doc["profiles"].to<JsonArray>();
    for (uint8_t i = 0; i < s_profileCount; ++i) {
        profileToJson(s_profiles[i], arr.add<JsonObject>());
    }
}

bool importConfigJson(const JsonDocument& doc) {
    if (!doc["profiles"].is<JsonArrayConst>()) return false;

    if (doc["device"].is<JsonObjectConst>()) {
        JsonObjectConst dev = doc["device"];
        s_device.activeProfile = dev["activeProfile"] | 0;
        if (dev["lightbar"].is<JsonObjectConst>()) {
            s_device.lightbarR = dev["lightbar"]["r"] | 0;
            s_device.lightbarG = dev["lightbar"]["g"] | 64;
            s_device.lightbarB = dev["lightbar"]["b"] | 255;
            s_device.lightbarBrightness = dev["lightbar"]["brightness"] | 180;
        }
        if (dev["display"].is<JsonObjectConst>()) {
            s_device.displayBrightness = dev["display"]["brightness"] | 200;
            if (dev["display"]["theme"].is<const char*>()) {
                s_device.theme = strToTheme(dev["display"]["theme"]);
            }
        }
        if (dev["wifi"].is<JsonObjectConst>()) {
            if (dev["wifi"]["mode"].is<const char*>()) {
                s_device.wifiStaMode = (strcmp(dev["wifi"]["mode"], "sta") == 0);
            }
            if (dev["wifi"]["apSsid"].is<const char*>()) {
                strlcpy(s_device.apSsid, dev["wifi"]["apSsid"], sizeof(s_device.apSsid));
            }
            if (dev["wifi"]["apPass"].is<const char*>()) {
                strlcpy(s_device.apPass, dev["wifi"]["apPass"], sizeof(s_device.apPass));
            }
            if (dev["wifi"]["staSsid"].is<const char*>()) {
                strlcpy(s_device.staSsid, dev["wifi"]["staSsid"], sizeof(s_device.staSsid));
            }
            if (dev["wifi"]["staPass"].is<const char*>()) {
                strlcpy(s_device.staPass, dev["wifi"]["staPass"], sizeof(s_device.staPass));
            }
        }
    }

    s_profileCount = 0;
    for (JsonObjectConst pObj : doc["profiles"].as<JsonArrayConst>()) {
        if (s_profileCount >= MAX_PROFILES) break;
        ProfileConfig& p = s_profiles[s_profileCount];
        p = ProfileConfig{};
        p.id = pObj["id"] | s_profileCount;
        jsonToProfile(pObj, p);
        s_profileCount++;
    }
    return s_profileCount > 0;
}

}  // namespace profile_store
