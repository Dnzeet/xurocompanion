#include "ui.h"
#include "power.h"
#include "ds4_input.h"
#include "profile_store.h"
#include "remap_engine.h"
#include "web_server.h"
#include <TFT_eSPI.h>

namespace ui {

namespace {

enum class Page : uint8_t {
    STATUS = 0,
    GYRO,
    PROFILES,
    LIGHTBAR,
    CONFIG_MODE,
    SETTINGS,
    COUNT
};

struct ThemePalette {
    uint16_t bg;
    uint16_t panel;
    uint16_t text;
    uint16_t muted;
    uint16_t accent;
    uint16_t ok;
    uint16_t warn;
};

ThemePalette getPalette(UiTheme theme) {
    switch (theme) {
        case UiTheme::AMOLED_MONO:
            return {0x0000, 0x18E3, 0xFFFF, 0x8410, 0xFFFF, 0x07E0, 0xFD20};
        case UiTheme::SKY_LIGHT:
            return {0xF7BE, 0xE73C, 0x10A2, 0x6B4D, 0x04BF, 0x0540, 0xD340};
        case UiTheme::DEFAULT_DARK:
        default:
            return {0x0841, 0x18C4, 0xFFFF, 0x9CD3, 0x3DDF, 0x2689, 0xFBE0};
    }
}

TFT_eSPI s_tft = TFT_eSPI();
Page s_page = Page::STATUS;
bool s_dirty = true;
uint32_t s_lastDrawMs = 0;
uint8_t s_lightbarPreset = 0;
uint8_t s_settingsCursor = 0;

struct LightPreset { const char* name; uint8_t r, g, b; };
const LightPreset kLightPresets[] = {
    {"Blue",   0,   64,  255},
    {"Cyan",   0,   220, 255},
    {"Green",  0,   255, 64},
    {"Purple", 180, 0,   255},
    {"Red",    255, 24,  24},
    {"White",  255, 255, 255},
    {"Off",    0,   0,   0}
};

// Button state tracking
struct BtnTracker {
    bool prevRaw = false;
    uint32_t pressStartMs = 0;
    uint32_t lastRepeatMs = 0;
    bool holdTriggered = false;
};

BtnTracker s_btnTop;
BtnTracker s_btnBot;
uint32_t s_lastTopPressMs = 0;

void displaySleepCallback() {
    s_tft.writecommand(0x28);  // TFT_DISPOFF
    s_tft.writecommand(0x10);  // TFT_SLPIN
}

void nextPage() {
    uint8_t p = (static_cast<uint8_t>(s_page) + 1) % static_cast<uint8_t>(Page::COUNT);
    s_page = static_cast<Page>(p);
    s_dirty = true;
}

void prevPage() {
    uint8_t p = static_cast<uint8_t>(s_page);
    p = (p == 0) ? (static_cast<uint8_t>(Page::COUNT) - 1) : (p - 1);
    s_page = static_cast<Page>(p);
    s_dirty = true;
}

void onTopClick() {
    // Top single click acts immediately (e.g. toggle DS4 pairing on Status page)
    if (s_page == Page::STATUS) {
        ds4_input::setPairingMode(!ds4_input::isPairingMode());
        s_dirty = true;
    } else if (s_page == Page::GYRO) {
        gyro_processor::startCalibration();
        s_dirty = true;
    } else if (s_page == Page::SETTINGS) {
        s_settingsCursor = (s_settingsCursor + 1) % 2;
        s_dirty = true;
    }
}

void onBottomClick() {
    auto& dev = profile_store::getDeviceConfig();
    switch (s_page) {
        case Page::STATUS:
            ds4_input::setPairingMode(!ds4_input::isPairingMode());
            break;
        case Page::GYRO: {
            auto& p = profile_store::getActiveProfile();
            uint8_t m = (static_cast<uint8_t>(p.gyro.mode) + 1) % 4;
            p.gyro.mode = static_cast<GyroMode>(m);
            profile_store::save();
            break;
        }
        case Page::PROFILES: {
            uint8_t count = profile_store::getProfileCount();
            if (count > 0) {
                uint8_t curIdx = 0;
                for (uint8_t i = 0; i < count; ++i) {
                    if (profile_store::getProfileByIndex(i)->id == dev.activeProfile) {
                        curIdx = i;
                        break;
                    }
                }
                uint8_t nextIdx = (curIdx + 1) % count;
                profile_store::selectProfile(profile_store::getProfileByIndex(nextIdx)->id);
                profile_store::save();
                remap_engine::resetState();
            }
            break;
        }
        case Page::LIGHTBAR: {
            s_lightbarPreset = (s_lightbarPreset + 1) % (sizeof(kLightPresets) / sizeof(kLightPresets[0]));
            const auto& lp = kLightPresets[s_lightbarPreset];
            dev.lightbarR = lp.r;
            dev.lightbarG = lp.g;
            dev.lightbarB = lp.b;
            ds4_input::setLightbar(dev.lightbarR, dev.lightbarG, dev.lightbarB, dev.lightbarBrightness);
            profile_store::save();
            break;
        }
        case Page::CONFIG_MODE:
            if (web_server::isRunning()) {
                web_server::stop();
            } else {
                web_server::start();
            }
            break;
        case Page::SETTINGS:
            if (s_settingsCursor == 0) {
                uint8_t t = (static_cast<uint8_t>(dev.theme) + 1) % 3;
                dev.theme = static_cast<UiTheme>(t);
            } else {
                if (dev.displayBrightness < 100) dev.displayBrightness = 150;
                else if (dev.displayBrightness < 220) dev.displayBrightness = 255;
                else dev.displayBrightness = 60;
                power::setBacklight(dev.displayBrightness);
            }
            profile_store::save();
            break;
        default:
            break;
    }
    s_dirty = true;
}

void handleButtons(uint32_t nowMs) {
    constexpr uint32_t HOLD_MS = 350;
    constexpr uint32_t REPEAT_MS = 350;
    constexpr uint32_t DOUBLE_CLICK_GAP_MS = 450;

    bool topDown = (digitalRead(power::PIN_BTN_TOP) == LOW);
    bool botDown = (digitalRead(power::PIN_BTN_BOT) == LOW);

    // Top button: double-click on press (<450ms) -> power off; single click acts immediately; hold 0.35s -> next page
    if (topDown && !s_btnTop.prevRaw) {
        if (s_lastTopPressMs != 0 && (nowMs - s_lastTopPressMs) < DOUBLE_CLICK_GAP_MS) {
            power::enterDeepSleep(displaySleepCallback);
            return;
        }
        s_lastTopPressMs = nowMs;
        s_btnTop.pressStartMs = nowMs;
        s_btnTop.lastRepeatMs = nowMs;
        s_btnTop.holdTriggered = false;
        onTopClick();
    } else if (topDown && s_btnTop.prevRaw) {
        if (!s_btnTop.holdTriggered && (nowMs - s_btnTop.pressStartMs) >= HOLD_MS) {
            s_btnTop.holdTriggered = true;
            s_btnTop.lastRepeatMs = nowMs;
            nextPage();
        } else if (s_btnTop.holdTriggered && (nowMs - s_btnTop.lastRepeatMs) >= REPEAT_MS) {
            s_btnTop.lastRepeatMs = nowMs;
            nextPage();
        }
    }
    s_btnTop.prevRaw = topDown;

    // Bottom button: hold 0.35s -> prev page (auto-repeat); click (on release) -> select/change
    if (botDown && !s_btnBot.prevRaw) {
        s_btnBot.pressStartMs = nowMs;
        s_btnBot.lastRepeatMs = nowMs;
        s_btnBot.holdTriggered = false;
    } else if (botDown && s_btnBot.prevRaw) {
        if (!s_btnBot.holdTriggered && (nowMs - s_btnBot.pressStartMs) >= HOLD_MS) {
            s_btnBot.holdTriggered = true;
            s_btnBot.lastRepeatMs = nowMs;
            prevPage();
        } else if (s_btnBot.holdTriggered && (nowMs - s_btnBot.lastRepeatMs) >= REPEAT_MS) {
            s_btnBot.lastRepeatMs = nowMs;
            prevPage();
        }
    } else if (!botDown && s_btnBot.prevRaw) {
        if (!s_btnBot.holdTriggered) {
            onBottomClick();
        }
    }
    s_btnBot.prevRaw = botDown;
}

const char* pageTitle(Page p) {
    switch (p) {
        case Page::STATUS:      return "STATUS";
        case Page::GYRO:        return "GYRO";
        case Page::PROFILES:    return "PROFILES";
        case Page::LIGHTBAR:    return "LIGHTBAR";
        case Page::CONFIG_MODE: return "CONFIG WEB";
        case Page::SETTINGS:    return "SETTINGS";
        default:                return "";
    }
}

const char* gyroModeName(GyroMode m) {
    switch (m) {
        case GyroMode::RIGHT_STICK: return "Right Stick";
        case GyroMode::LEFT_STICK:  return "Left Stick";
        case GyroMode::STEERING:    return "Steering";
        default:                    return "Off";
    }
}

const char* themeName(UiTheme t) {
    switch (t) {
        case UiTheme::AMOLED_MONO: return "AMOLED Mono";
        case UiTheme::SKY_LIGHT:   return "Sky Light";
        default:                   return "Default";
    }
}

void drawHeader(const ThemePalette& pal) {
    s_tft.fillRect(0, 0, 240, 22, pal.panel);
    s_tft.setTextColor(pal.accent, pal.panel);
    s_tft.setTextFont(2);
    s_tft.setCursor(8, 3);
    s_tft.print(pageTitle(s_page));

    // Page dots on right
    for (uint8_t i = 0; i < static_cast<uint8_t>(Page::COUNT); ++i) {
        uint16_t col = (i == static_cast<uint8_t>(s_page)) ? pal.accent : pal.muted;
        s_tft.fillCircle(176 + i * 10, 11, 2, col);
    }
}

void renderPage(const Ds4State& ds4,
                const gyro_processor::GyroOutput& gyro,
                bool bleConnected,
                uint16_t hidRateHz) {
    const auto& dev = profile_store::getDeviceConfig();
    const auto& prof = profile_store::getActiveProfile();
    ThemePalette pal = getPalette(dev.theme);

    if (s_dirty) {
        s_tft.fillScreen(pal.bg);
        drawHeader(pal);
        s_dirty = false;
    }

    s_tft.setTextFont(2);
    auto bat = power::getCachedBattery();

    switch (s_page) {
        case Page::STATUS: {
            s_tft.fillRoundRect(6, 28, 228, 46, 6, pal.panel);
            s_tft.setCursor(14, 34);
            s_tft.setTextColor(pal.text, pal.panel);
            s_tft.print("DS4: ");
            s_tft.setTextColor(ds4.connected ? pal.ok : pal.warn, pal.panel);
            if (ds4.connected) {
                s_tft.printf("Connected (%d%%)   ", (ds4.battery * 100) / 255);
            } else if (ds4_input::isPairingMode()) {
                s_tft.print("PAIRING (PS+Share)");
            } else {
                s_tft.print("Waiting...        ");
            }

            s_tft.setCursor(14, 54);
            s_tft.setTextColor(pal.text, pal.panel);
            s_tft.print("BLE: ");
            s_tft.setTextColor(bleConnected ? pal.ok : pal.muted, pal.panel);
            s_tft.printf("%s (%3d Hz)   ", bleConnected ? "Active" : "Adv", hidRateHz);

            s_tft.fillRoundRect(6, 80, 228, 48, 6, pal.panel);
            s_tft.setCursor(14, 86);
            s_tft.setTextColor(pal.muted, pal.panel);
            s_tft.printf("Profile: %-16s", prof.name);
            s_tft.setCursor(14, 106);
            if (bat.valid) {
                s_tft.printf("TTGO Bat: %d%% (%dmV)   ", bat.percent, bat.millivolts);
            } else {
                s_tft.print("Power: USB               ");
            }
            break;
        }

        case Page::GYRO: {
            s_tft.fillRoundRect(6, 28, 228, 100, 6, pal.panel);
            s_tft.setCursor(14, 34);
            s_tft.setTextColor(pal.text, pal.panel);
            s_tft.printf("Mode: %-14s", gyroModeName(prof.gyro.mode));

            s_tft.setCursor(14, 56);
            s_tft.setTextColor(pal.muted, pal.panel);
            if (gyro_processor::isCalibrating()) {
                s_tft.printf("Calibrating: %3d%%      ", int(gyro_processor::getCalibrationProgress() * 100));
            } else {
                s_tft.printf("X:%+6.1f Y:%+6.1f   ", gyro.rawDegPerSec[0], gyro.rawDegPerSec[1]);
            }

            // Output bar indicator
            int barX = 120 + static_cast<int>(gyro.outX * 90.0f);
            s_tft.fillRect(26, 86, 188, 12, pal.bg);
            s_tft.fillRect(119, 84, 2, 16, pal.muted);
            s_tft.fillCircle(constrain(barX, 30, 210), 92, 5, gyro.active ? pal.ok : pal.muted);

            s_tft.setCursor(14, 108);
            s_tft.setTextColor(pal.muted, pal.panel);
            s_tft.print("Bot:Mode  Top:Calibrate");
            break;
        }

        case Page::PROFILES: {
            s_tft.fillRoundRect(6, 28, 228, 100, 6, pal.panel);
            uint8_t count = profile_store::getProfileCount();
            for (uint8_t i = 0; i < count && i < 4; ++i) {
                auto* p = profile_store::getProfileByIndex(i);
                bool active = (p->id == dev.activeProfile);
                s_tft.setCursor(14, 34 + i * 22);
                s_tft.setTextColor(active ? pal.accent : pal.text, pal.panel);
                s_tft.printf("%s %-18s", active ? ">" : " ", p->name);
            }
            break;
        }

        case Page::LIGHTBAR: {
            s_tft.fillRoundRect(6, 28, 228, 100, 6, pal.panel);
            uint16_t preview = s_tft.color565(dev.lightbarR, dev.lightbarG, dev.lightbarB);
            s_tft.fillRoundRect(16, 40, 54, 54, 8, preview);
            s_tft.setCursor(82, 46);
            s_tft.setTextColor(pal.text, pal.panel);
            s_tft.printf("RGB: %d,%d,%d   ", dev.lightbarR, dev.lightbarG, dev.lightbarB);
            s_tft.setCursor(82, 68);
            s_tft.setTextColor(pal.muted, pal.panel);
            s_tft.printf("Bright: %d      ", dev.lightbarBrightness);
            s_tft.setCursor(14, 108);
            s_tft.print("Click Bot: Next Color");
            break;
        }

        case Page::CONFIG_MODE: {
            s_tft.fillRoundRect(6, 28, 228, 100, 6, pal.panel);
            bool on = web_server::isRunning();
            s_tft.setCursor(14, 36);
            s_tft.setTextColor(on ? pal.ok : pal.muted, pal.panel);
            s_tft.printf("Web UI: %s          ", on ? "RUNNING" : "OFF");
            s_tft.setCursor(14, 58);
            s_tft.setTextColor(pal.text, pal.panel);
            s_tft.printf("SSID: %-18s", web_server::getSsidString().c_str());
            s_tft.setCursor(14, 78);
            s_tft.printf("IP:   %-18s", web_server::getIpString().c_str());
            s_tft.setCursor(14, 106);
            s_tft.setTextColor(pal.muted, pal.panel);
            s_tft.print("Click Bot: Toggle WiFi");
            break;
        }

        case Page::SETTINGS: {
            s_tft.fillRoundRect(6, 28, 228, 100, 6, pal.panel);
            s_tft.setCursor(14, 40);
            s_tft.setTextColor(s_settingsCursor == 0 ? pal.accent : pal.text, pal.panel);
            s_tft.printf("%s Theme: %-12s", s_settingsCursor == 0 ? ">" : " ", themeName(dev.theme));
            s_tft.setCursor(14, 66);
            s_tft.setTextColor(s_settingsCursor == 1 ? pal.accent : pal.text, pal.panel);
            s_tft.printf("%s Bright: %-4d       ", s_settingsCursor == 1 ? ">" : " ", dev.displayBrightness);
            s_tft.setCursor(14, 106);
            s_tft.setTextColor(pal.muted, pal.panel);
            s_tft.print("Top:Sel  Bot:Change");
            break;
        }

        default:
            break;
    }
}

}  // namespace

void init() {
    s_tft.init();
    s_tft.setRotation(1);  // Landscape 240x135
    power::setBacklight(profile_store::getDeviceConfig().displayBrightness);
}

void showSplash() {
    ThemePalette pal = getPalette(profile_store::getDeviceConfig().theme);
    s_tft.fillScreen(pal.bg);
    s_tft.setTextColor(pal.accent, pal.bg);
    s_tft.setTextFont(4);
    s_tft.setCursor(38, 38);
    s_tft.print("DS4 BRIDGE");

    s_tft.setTextColor(pal.muted, pal.bg);
    s_tft.setTextFont(2);
    s_tft.setCursor(66, 78);
    s_tft.print("FW BY DNZEEY");
    delay(900);
    s_dirty = true;
}

void update(const Ds4State& ds4,
            const gyro_processor::GyroOutput& gyro,
            bool bleConnected,
            uint16_t hidRateHz) {
    uint32_t now = millis();
    handleButtons(now);

    if (s_dirty || (now - s_lastDrawMs >= 80)) {
        s_lastDrawMs = now;
        renderPage(ds4, gyro, bleConnected, hidRateHz);
    }
}

}  // namespace ui
