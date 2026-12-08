#include "hid_output.h"
#include <btstack.h>
#include <ble/att_db_util.h>
#include <ble/gatt-service/hids_device.h>
#include <ble/gatt-service/battery_service_server.h>
#include <ble/gatt-service/device_information_service_server.h>
#include <cstring>

namespace hid_output {

namespace {

// Standard USB/BLE HID Gamepad Report Descriptor (Report ID 1 Input, Report ID 2 Output)
// Matches HidGamepadReport (13 bytes):
//   buttons (2B), hat (1B), X (2B), Y (2B), Z (2B), Rz (2B), Rx (1B), Ry (1B)
const uint8_t kHidReportDescriptor[] = {
    0x05, 0x01,        // Usage Page (Generic Desktop Ctrls)
    0x09, 0x05,        // Usage (Game Pad)
    0xA1, 0x01,        // Collection (Application)
    0x85, 0x01,        //   Report ID (1)

    // 16 Buttons (2 bytes)
    0x05, 0x09,        //   Usage Page (Button)
    0x19, 0x01,        //   Usage Minimum (0x01)
    0x29, 0x10,        //   Usage Maximum (0x10)
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x01,        //   Logical Maximum (1)
    0x75, 0x01,        //   Report Size (1)
    0x95, 0x10,        //   Report Count (16)
    0x81, 0x02,        //   Input (Data,Var,Abs)

    // Hat Switch / D-Pad (4 bits + 4 bits padding = 1 byte)
    0x05, 0x01,        //   Usage Page (Generic Desktop Ctrls)
    0x09, 0x39,        //   Usage (Hat switch)
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x07,        //   Logical Maximum (7)
    0x35, 0x00,        //   Physical Minimum (0)
    0x46, 0x3B, 0x01,  //   Physical Maximum (315)
    0x65, 0x14,        //   Unit (System: English Rotation, Length: Centimeter -> Degrees)
    0x75, 0x04,        //   Report Size (4)
    0x95, 0x01,        //   Report Count (1)
    0x81, 0x42,        //   Input (Data,Var,Abs,Null)
    0x75, 0x04,        //   Report Size (4) - Padding
    0x95, 0x01,        //   Report Count (1)
    0x81, 0x01,        //   Input (Const,Array,Abs)

    // 4x 16-bit Stick Axes: X, Y (Left), Z, Rz (Right)
    0x05, 0x01,        //   Usage Page (Generic Desktop Ctrls)
    0x09, 0x30,        //   Usage (X)
    0x09, 0x31,        //   Usage (Y)
    0x09, 0x32,        //   Usage (Z)
    0x09, 0x35,        //   Usage (Rz)
    0x16, 0x01, 0x80,  //   Logical Minimum (-32767)
    0x26, 0xFF, 0x7F,  //   Logical Maximum (32767)
    0x75, 0x10,        //   Report Size (16)
    0x95, 0x04,        //   Report Count (4)
    0x81, 0x02,        //   Input (Data,Var,Abs)

    // 2x 8-bit Analog Triggers: Rx (L2), Ry (R2)
    0x09, 0x33,        //   Usage (Rx)
    0x09, 0x34,        //   Usage (Ry)
    0x15, 0x00,        //   Logical Minimum (0)
    0x26, 0xFF, 0x00,  //   Logical Maximum (255)
    0x75, 0x08,        //   Report Size (8)
    0x95, 0x02,        //   Report Count (2)
    0x81, 0x02,        //   Input (Data,Var,Abs)

    // Optional Output Report (Report ID 2: 2 bytes rumble weak/strong)
    0x85, 0x02,        //   Report ID (2)
    0x05, 0x0F,        //   Usage Page (Physical Interface Device)
    0x09, 0x97,        //   Usage (DC Enable Actuators / Generic Output)
    0x15, 0x00,        //   Logical Minimum (0)
    0x26, 0xFF, 0x00,  //   Logical Maximum (255)
    0x75, 0x08,        //   Report Size (8)
    0x95, 0x02,        //   Report Count (2)
    0x91, 0x02,        //   Output (Data,Var,Abs)

    0xC0               // End Collection
};

// BLE Advertising Data: Flags + Complete 16-bit UUID (0x1812 HID) + Appearance (Gamepad 0x03C4) + Name
const uint8_t kAdvData[] = {
    0x02, BLUETOOTH_DATA_TYPE_FLAGS, 0x06,
    0x03, BLUETOOTH_DATA_TYPE_COMPLETE_LIST_OF_16_BIT_SERVICE_CLASS_UUIDS, 0x12, 0x18,
    0x03, BLUETOOTH_DATA_TYPE_APPEARANCE, 0xC4, 0x03,
    0x0B, BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME,
    'D', 'S', '4', ' ', 'B', 'r', 'i', 'd', 'g', 'e'
};

hci_con_handle_t s_conHandle = HCI_CON_HANDLE_INVALID;
bool s_notificationsEnabled = false;
bool s_sendPending = false;

HidGamepadReport s_pendingReport{};
portMUX_TYPE s_reportMux = portMUX_INITIALIZER_UNLOCKED;

RumbleCallback s_rumbleCb = nullptr;
btstack_packet_callback_registration_t s_hciReg;
btstack_packet_callback_registration_t s_smReg;

uint32_t s_reportCount = 0;
uint32_t s_lastRateCheckMs = 0;
uint16_t s_reportRateHz = 0;

void buildGattDatabase() {
    att_db_util_init();

    // Generic Access Service (0x1800)
    att_db_util_add_service_uuid16(ORG_BLUETOOTH_SERVICE_GENERIC_ACCESS);
    att_db_util_add_characteristic_uuid16(
        ORG_BLUETOOTH_CHARACTERISTIC_GAP_DEVICE_NAME,
        ATT_PROPERTY_READ,
        ATT_SECURITY_NONE, ATT_SECURITY_NONE,
        reinterpret_cast<uint8_t*>(const_cast<char*>("DS4 Bridge")), 10);
    uint8_t appearance[2] = {0xC4, 0x03};  // Gamepad (964)
    att_db_util_add_characteristic_uuid16(
        ORG_BLUETOOTH_CHARACTERISTIC_GAP_APPEARANCE,
        ATT_PROPERTY_READ,
        ATT_SECURITY_NONE, ATT_SECURITY_NONE,
        appearance, sizeof(appearance));

    // Generic Attribute Service (0x1801)
    att_db_util_add_service_uuid16(ORG_BLUETOOTH_SERVICE_GENERIC_ATTRIBUTE);

    // Device Information, Battery, and HID Services
    device_information_service_server_init();
    device_information_service_server_set_manufacturer_name("DNZEEY");
    device_information_service_server_set_model_number("TTGO-DS4-Bridge");
    device_information_service_server_set_pnp_id(0x02, 0x054C, 0x09CC, 0x0100);

    battery_service_server_init(100);

    // HID Service (1 Input report, 1 Output report, 0 Feature reports)
    hids_device_init(0, kHidReportDescriptor, sizeof(kHidReportDescriptor));
}

void hidsPacketHandler(uint8_t packet_type, uint16_t channel, uint8_t* packet, uint16_t size) {
    UNUSED(channel);
    UNUSED(size);
    if (packet_type != HCI_EVENT_PACKET) return;
    if (hci_event_packet_get_type(packet) != HCI_EVENT_HIDS_META) return;

    switch (hci_event_hids_meta_get_subevent_code(packet)) {
        case HIDS_SUBEVENT_INPUT_REPORT_ENABLE:
            s_conHandle = hids_subevent_input_report_enable_get_con_handle(packet);
            s_notificationsEnabled = hids_subevent_input_report_enable_get_enable(packet) != 0;
            s_sendPending = false;
            break;

        case HIDS_SUBEVENT_CAN_SEND_NOW: {
            if (s_conHandle != HCI_CON_HANDLE_INVALID && s_notificationsEnabled) {
                HidGamepadReport copy;
                portENTER_CRITICAL(&s_reportMux);
                copy = s_pendingReport;
                s_sendPending = false;
                portEXIT_CRITICAL(&s_reportMux);

                hids_device_send_input_report_for_id(
                    s_conHandle, 1,
                    reinterpret_cast<const uint8_t*>(&copy), sizeof(copy));
                s_reportCount++;
            } else {
                s_sendPending = false;
            }
            break;
        }

        case HIDS_SUBEVENT_SET_REPORT: {
            if (s_rumbleCb && size >= 6) {
                // Report ID 2: [weak, strong]
                const uint8_t* data = hids_subevent_set_report_get_report_data(packet);
                uint16_t len = hids_subevent_set_report_get_report_length(packet);
                if (len >= 2) {
                    s_rumbleCb(data[0], data[1]);
                }
            }
            break;
        }

        default:
            break;
    }
}

void hciPacketHandler(uint8_t packet_type, uint16_t channel, uint8_t* packet, uint16_t size) {
    UNUSED(channel);
    UNUSED(size);
    if (packet_type != HCI_EVENT_PACKET) return;

    switch (hci_event_packet_get_type(packet)) {
        case HCI_EVENT_LE_META:
            if (hci_event_le_meta_get_subevent_code(packet) == HCI_SUBEVENT_LE_CONNECTION_COMPLETE) {
                s_conHandle = hci_subevent_le_connection_complete_get_connection_handle(packet);
            }
            break;

        case HCI_EVENT_DISCONNECTION_COMPLETE: {
            hci_con_handle_t handle = hci_event_disconnection_complete_get_connection_handle(packet);
            if (handle == s_conHandle) {
                s_conHandle = HCI_CON_HANDLE_INVALID;
                s_notificationsEnabled = false;
                s_sendPending = false;
                gap_advertisements_enable(1);
            }
            break;
        }

        default:
            break;
    }
}

void smPacketHandler(uint8_t packet_type, uint16_t channel, uint8_t* packet, uint16_t size) {
    UNUSED(channel);
    UNUSED(size);
    if (packet_type != HCI_EVENT_PACKET) return;
    if (hci_event_packet_get_type(packet) == SM_EVENT_JUST_WORKS_REQUEST) {
        sm_just_works_confirm(sm_event_just_works_request_get_handle(packet));
    }
}

}  // namespace

void init() {
    buildGattDatabase();

    att_server_init(att_db_util_get_address(), nullptr, nullptr);
    hids_device_register_packet_handler(hidsPacketHandler);

    s_hciReg.callback = &hciPacketHandler;
    hci_add_event_handler(&s_hciReg);

    sm_set_io_capabilities(IO_CAPABILITY_NO_INPUT_NO_OUTPUT);
    sm_set_authentication_requirements(SM_AUTHREQ_BONDING);
    s_smReg.callback = &smPacketHandler;
    sm_add_event_handler(&s_smReg);

    uint16_t advIntMin = 0x0030;  // 30 ms
    uint16_t advIntMax = 0x0060;  // 60 ms
    bd_addr_t nullAddr;
    memset(nullAddr, 0, sizeof(nullAddr));
    gap_advertisements_set_params(advIntMin, advIntMax, 0, 0, nullAddr, 0x07, 0x00);
    gap_advertisements_set_data(sizeof(kAdvData), const_cast<uint8_t*>(kAdvData));
    gap_advertisements_enable(1);
}

void setRumbleCallback(RumbleCallback cb) {
    s_rumbleCb = cb;
}

void sendReport(const HidGamepadReport& report) {
    uint32_t now = millis();
    if (now - s_lastRateCheckMs >= 1000) {
        s_reportRateHz = static_cast<uint16_t>(s_reportCount);
        s_reportCount = 0;
        s_lastRateCheckMs = now;
    }

    if (s_conHandle == HCI_CON_HANDLE_INVALID || !s_notificationsEnabled) {
        return;
    }

    bool needRequest = false;
    portENTER_CRITICAL(&s_reportMux);
    s_pendingReport = report;
    if (!s_sendPending) {
        s_sendPending = true;
        needRequest = true;
    }
    portEXIT_CRITICAL(&s_reportMux);

    if (needRequest) {
        hids_device_request_can_send_now_event(s_conHandle);
    }
}

void setBatteryLevel(uint8_t percent) {
    battery_service_server_set_battery_value(constrain(percent, 0, 100));
}

void setAdvertising(bool enabled) {
    gap_advertisements_enable(enabled ? 1 : 0);
}

bool isConnected() {
    return s_conHandle != HCI_CON_HANDLE_INVALID && s_notificationsEnabled;
}

uint16_t getReportRateHz() {
    return s_reportRateHz;
}

}  // namespace hid_output
