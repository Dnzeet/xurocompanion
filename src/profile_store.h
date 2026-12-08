#pragma once

#include "types.h"
#include <ArduinoJson.h>

namespace profile_store {

void init();

DeviceConfig& getDeviceConfig();
uint8_t getProfileCount();
ProfileConfig& getActiveProfile();
ProfileConfig* getProfileById(uint8_t id);
ProfileConfig* getProfileByIndex(uint8_t index);

bool selectProfile(uint8_t id);
int createProfile(const char* name);
bool duplicateProfile(uint8_t srcId, const char* newName);
bool renameProfile(uint8_t id, const char* newName);
bool deleteProfile(uint8_t id);

void save();
void factoryReset();

/// JSON serialization / deserialization (schemaVersion 1)
void exportConfigJson(JsonDocument& doc);
bool importConfigJson(const JsonDocument& doc);

void profileToJson(const ProfileConfig& p, JsonObject obj);
bool jsonToProfile(JsonObjectConst obj, ProfileConfig& p);

}  // namespace profile_store
