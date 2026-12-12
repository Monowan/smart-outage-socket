#include <Arduino.h>
#include <PubSubClient.h>
#include "PlatformCompat.h"
#include <ArduinoJson.h>
#include "MqttSmartHome.h"
#include "ConfigPins.h"
#include "IOControls.h"

MqttSmartHome::MqttSmartHome()
    : _mqtt(nullptr)
    , _wifiClient(nullptr)
    , _st(nullptr)
    , _io(nullptr)
    , _cfg(nullptr)
    , _sens(nullptr)
{
    _clientId[0] = '\0';
    topicBuf[0] = '\0';
}

MqttSmartHome::~MqttSmartHome() {
    if (_mqtt != nullptr) {
        delete _mqtt;
        _mqtt = nullptr;
    }
    if (_wifiClient != nullptr) {
        delete _wifiClient;
        _wifiClient = nullptr;
    }
}

void MqttSmartHome::begin(const AppConfig& cfg, RuntimeStatus& st, IOControls& ioCtrl) {
    _cfg = &cfg;
    _st = &st;
    _io = &ioCtrl;
    _enabled = cfg.mqttEnabled && strlen(cfg.mqttServer) > 0;

    if (!_enabled) {
        return;
    }

    strncpy(_clientId, cfg.deviceName, sizeof(_clientId) - 1);
    _clientId[sizeof(_clientId) - 1] = '\0';

    _wifiClient = new WiFiClient();
    if (_wifiClient == nullptr) {
        _enabled = false;
        return;
    }

    _mqtt = new PubSubClient(*_wifiClient);
    if (_mqtt == nullptr) {
        delete _wifiClient;
        _wifiClient = nullptr;
        _enabled = false;
        return;
    }

    _mqtt->setServer(cfg.mqttServer, cfg.mqttPort);
    _mqtt->setBufferSize(768);

    _connected = false;
    _discoveryPublished = false;
    _lastRelayOn = false;
    _lastConnectMs = 0;
    _lastPublishMs = 0;
    _lastReconnectMs = 0;
}

void MqttSmartHome::tick(uint32_t nowMs, const AppConfig& cfg,
                         RuntimeStatus& st, double totalWh,
                         const SensorReadings& sens,
                         IOControls& ioCtrl)
{
    _sens = &sens;

    if (!_enabled) {
        return;
    }

    if (!st.wifiConnected) {
        if (_connected) {
            _connected = false;
            _discoveryPublished = false;
        }
        return;
    }

    if (_mqtt == nullptr) {
        return;
    }

    _mqtt->loop();

    // Неблокуюче перепідключення раз на 15000 мс
    if (!_mqtt->connected()) {
        if (_connected) {
            _connected = false;
            _discoveryPublished = false;
        }
        if (nowMs - _lastReconnectMs >= 15000UL) {
            _lastReconnectMs = nowMs;
            connectMqtt(cfg);
        }
        return;
    }

    if (!_connected) {
        _connected = true;
        publishAvailability(true);
        publishDiscovery(cfg);
        _discoveryPublished = true;
        _lastPublishMs = nowMs;
    }

    // Публікація стану раз на 10000 мс або негайно при зміні реле
    bool relayChanged = (st.relayOn != _lastRelayOn);
    if (relayChanged || (nowMs - _lastPublishMs >= 10000UL)) {
        _lastRelayOn = st.relayOn;
        _lastPublishMs = nowMs;
        publishState(cfg, st, totalWh, sens);
    }
}

void MqttSmartHome::connectMqtt(const AppConfig& cfg) {
    char willTopic[96];
    snprintf(willTopic, sizeof(willTopic), "%s/availability", cfg.mqttPrefix);
    if (_mqtt->connect(_clientId, nullptr, nullptr,
                       willTopic, 0, true, "offline")) {
        // Підписка на команди
        snprintf(topicBuf, sizeof(topicBuf), "%s/set", cfg.mqttPrefix);
        _mqtt->subscribe(topicBuf);
        snprintf(topicBuf, sizeof(topicBuf), "%s/thermostat/set_temp", cfg.mqttPrefix);
        _mqtt->subscribe(topicBuf);
        // Підписка на мультиреле
        snprintf(topicBuf, sizeof(topicBuf), "%s/relay/+/set", cfg.mqttPrefix);
        _mqtt->subscribe(topicBuf);
    }
}

void MqttSmartHome::publishAvailability(bool online) {
    if (_mqtt == nullptr || !_mqtt->connected()) return;
    snprintf(topicBuf, sizeof(topicBuf), "%s/availability", _cfg->mqttPrefix);
    _mqtt->publish(topicBuf, online ? "online" : "offline", true);
}

void MqttSmartHome::publishDiscovery(const AppConfig& cfg) {
    if (_mqtt == nullptr || !_mqtt->connected()) return;

    char topic[96];
    char payload[256];

    // --- Switch: main relay ---
    {
        { DynamicJsonDocument doc(256);
            doc["name"] = "Relay";
            doc["unique_id"] = String(cfg.deviceName) + "_relay";
            doc["command_topic"] = String(cfg.mqttPrefix) + "/set";
            doc["state_topic"] = String(cfg.mqttPrefix) + "/state";
            doc["availability_topic"] = String(cfg.mqttPrefix) + "/availability";
            doc["payload_on"] = "ON";
            doc["payload_off"] = "OFF";
            JsonArray ids = doc["device"]["identifiers"].createNestedArray();
            ids.add(cfg.deviceName);
            doc["device"]["name"] = "Smart Socket";
            size_t n = serializeJson(doc, payload, sizeof(payload));
            snprintf(topic, sizeof(topic), "homeassistant/switch/%s/relay/config", cfg.deviceName);
            _mqtt->publish(topic, reinterpret_cast<const uint8_t*>(payload), n, true);
        }
    }

    // --- Climate: thermostat ---
    {
        { DynamicJsonDocument doc(384);
            doc["name"] = "Thermostat";
            doc["unique_id"] = String(cfg.deviceName) + "_climate";
            doc["mode_command_topic"] = String(cfg.mqttPrefix) + "/set";
            doc["mode_state_topic"] = String(cfg.mqttPrefix) + "/state";
            doc["temperature_command_topic"] = String(cfg.mqttPrefix) + "/thermostat/set_temp";
            doc["temperature_state_topic"] = String(cfg.mqttPrefix) + "/temperature";
            doc["current_temperature_topic"] = String(cfg.mqttPrefix) + "/temperature";
            doc["availability_topic"] = String(cfg.mqttPrefix) + "/availability";
            doc["modes"][0] = "off";
            doc["modes"][1] = "heat";
            doc["min_temp"] = 5.0;
            doc["max_temp"] = 35.0;
            doc["temp_step"] = 0.5;
            JsonArray ids = doc["device"]["identifiers"].createNestedArray();
            ids.add(cfg.deviceName);
            doc["device"]["name"] = "Smart Socket";
            size_t n = serializeJson(doc, payload, sizeof(payload));
            snprintf(topic, sizeof(topic), "homeassistant/climate/%s/thermostat/config", cfg.deviceName);
            _mqtt->publish(topic, reinterpret_cast<const uint8_t*>(payload), n, true);
        }
    }

    // --- Sensor: Temperature ---
    {
        { DynamicJsonDocument doc(256);
            doc["name"] = "Temperature";
            doc["unique_id"] = String(cfg.deviceName) + "_temperature";
            doc["state_topic"] = String(cfg.mqttPrefix) + "/temperature";
            doc["unit_of_measurement"] = "°C";
            doc["device_class"] = "temperature";
            doc["availability_topic"] = String(cfg.mqttPrefix) + "/availability";
            JsonArray ids = doc["device"]["identifiers"].createNestedArray();
            ids.add(cfg.deviceName);
            doc["device"]["name"] = "Smart Socket";
            size_t n = serializeJson(doc, payload, sizeof(payload));
            snprintf(topic, sizeof(topic), "homeassistant/sensor/%s/temperature/config", cfg.deviceName);
            _mqtt->publish(topic, reinterpret_cast<const uint8_t*>(payload), n, true);
        }
    }

    // --- Sensor: Humidity ---
    {
        { DynamicJsonDocument doc(256);
            doc["name"] = "Humidity";
            doc["unique_id"] = String(cfg.deviceName) + "_humidity";
            doc["state_topic"] = String(cfg.mqttPrefix) + "/humidity";
            doc["unit_of_measurement"] = "%";
            doc["device_class"] = "humidity";
            doc["availability_topic"] = String(cfg.mqttPrefix) + "/availability";
            JsonArray ids = doc["device"]["identifiers"].createNestedArray();
            ids.add(cfg.deviceName);
            doc["device"]["name"] = "Smart Socket";
            size_t n = serializeJson(doc, payload, sizeof(payload));
            snprintf(topic, sizeof(topic), "homeassistant/sensor/%s/humidity/config", cfg.deviceName);
            _mqtt->publish(topic, reinterpret_cast<const uint8_t*>(payload), n, true);
        }
    }

    // --- Sensor: Voltage ---
    {
        { DynamicJsonDocument doc(256);
            doc["name"] = "Voltage";
            doc["unique_id"] = String(cfg.deviceName) + "_voltage";
            doc["state_topic"] = String(cfg.mqttPrefix) + "/voltage";
            doc["unit_of_measurement"] = "V";
            doc["device_class"] = "voltage";
            doc["availability_topic"] = String(cfg.mqttPrefix) + "/availability";
            JsonArray ids = doc["device"]["identifiers"].createNestedArray();
            ids.add(cfg.deviceName);
            doc["device"]["name"] = "Smart Socket";
            size_t n = serializeJson(doc, payload, sizeof(payload));
            snprintf(topic, sizeof(topic), "homeassistant/sensor/%s/voltage/config", cfg.deviceName);
            _mqtt->publish(topic, reinterpret_cast<const uint8_t*>(payload), n, true);
        }
    }

    // --- Sensor: Energy (total_increasing, kWh) ---
    {
        { DynamicJsonDocument doc(256);
            doc["name"] = "Energy";
            doc["unique_id"] = String(cfg.deviceName) + "_energy";
            doc["state_topic"] = String(cfg.mqttPrefix) + "/energy";
            doc["unit_of_measurement"] = "kWh";
            doc["device_class"] = "energy";
            doc["state_class"] = "total_increasing";
            doc["availability_topic"] = String(cfg.mqttPrefix) + "/availability";
            JsonArray ids = doc["device"]["identifiers"].createNestedArray();
            ids.add(cfg.deviceName);
            doc["device"]["name"] = "Smart Socket";
            size_t n = serializeJson(doc, payload, sizeof(payload));
            snprintf(topic, sizeof(topic), "homeassistant/sensor/%s/energy/config", cfg.deviceName);
            _mqtt->publish(topic, reinterpret_cast<const uint8_t*>(payload), n, true);
        }
    }

    // --- Binary Sensor: Voltage Alert ---
    {
        { DynamicJsonDocument doc(256);
            doc["name"] = "Voltage Alert";
            doc["unique_id"] = String(cfg.deviceName) + "_voltage_alert";
            doc["state_topic"] = String(cfg.mqttPrefix) + "/voltage_alert";
            doc["availability_topic"] = String(cfg.mqttPrefix) + "/availability";
            doc["payload_on"] = "1";
            doc["payload_off"] = "0";
            doc["device_class"] = "problem";
            JsonArray ids = doc["device"]["identifiers"].createNestedArray();
            ids.add(cfg.deviceName);
            doc["device"]["name"] = "Smart Socket";
            size_t n = serializeJson(doc, payload, sizeof(payload));
            snprintf(topic, sizeof(topic), "homeassistant/binary_sensor/%s/voltage_alert/config", cfg.deviceName);
            _mqtt->publish(topic, reinterpret_cast<const uint8_t*>(payload), n, true);
        }
    }

    // --- Binary Sensor: Outage Active Now ---
    {
        { DynamicJsonDocument doc(256);
            doc["name"] = "Outage Active";
            doc["unique_id"] = String(cfg.deviceName) + "_outage_active";
            doc["state_topic"] = String(cfg.mqttPrefix) + "/outage_active";
            doc["availability_topic"] = String(cfg.mqttPrefix) + "/availability";
            doc["payload_on"] = "1";
            doc["payload_off"] = "0";
            doc["device_class"] = "power";
            JsonArray ids = doc["device"]["identifiers"].createNestedArray();
            ids.add(cfg.deviceName);
            doc["device"]["name"] = "Smart Socket";
            size_t n = serializeJson(doc, payload, sizeof(payload));
            snprintf(topic, sizeof(topic), "homeassistant/binary_sensor/%s/outage_active/config", cfg.deviceName);
            _mqtt->publish(topic, reinterpret_cast<const uint8_t*>(payload), n, true);
        }
    }

    // --- Multi-Relay Discovery ---
    extern std::vector<RelayChannel> g_relays;
    for (const auto& r : g_relays) {
        if (!r.enabled) continue;
        { DynamicJsonDocument doc(384);
            char nameBuf[32];
            snprintf(nameBuf, sizeof(nameBuf), "Relay %d", r.id);
            doc["name"] = nameBuf;
            char uidBuf[48];
            snprintf(uidBuf, sizeof(uidBuf), "%s_relay_%d", cfg.deviceName, r.id);
            doc["unique_id"] = uidBuf;
            char cmdBuf[64];
            snprintf(cmdBuf, sizeof(cmdBuf), "%s/relay/%d/set", cfg.mqttPrefix, r.id);
            doc["command_topic"] = cmdBuf;
            char stateBuf[64];
            snprintf(stateBuf, sizeof(stateBuf), "%s/relay/%d/state", cfg.mqttPrefix, r.id);
            doc["state_topic"] = stateBuf;
            doc["availability_topic"] = String(cfg.mqttPrefix) + "/availability";
            doc["payload_on"] = "ON";
            doc["payload_off"] = "OFF";
            JsonArray ids = doc["device"]["identifiers"].createNestedArray();
            ids.add(cfg.deviceName);
            doc["device"]["name"] = "Smart Socket";
            size_t n = serializeJson(doc, payload, sizeof(payload));
            snprintf(topic, sizeof(topic), "homeassistant/switch/%s/relay_%d/config", cfg.deviceName, r.id);
            _mqtt->publish(topic, reinterpret_cast<const uint8_t*>(payload), n, true);
        }
    }

    // --- Input Discovery ---
    extern std::vector<InputChannel> g_inputs;
    for (const auto& in : g_inputs) {
        if (!in.enabled) continue;
        if (in.mode == IN_DIGITAL_DIRECT || in.mode == IN_DIGITAL_LATCH) {
            // Binary sensor
            { DynamicJsonDocument doc(256);
                char nameBuf[32];
                snprintf(nameBuf, sizeof(nameBuf), "Input %d", in.id);
                doc["name"] = nameBuf;
                char uidBuf[48];
                snprintf(uidBuf, sizeof(uidBuf), "%s_input_%d", cfg.deviceName, in.id);
                doc["unique_id"] = uidBuf;
                char stateBuf[64];
                snprintf(stateBuf, sizeof(stateBuf), "%s/input/%d/state", cfg.mqttPrefix, in.id);
                doc["state_topic"] = stateBuf;
                doc["availability_topic"] = String(cfg.mqttPrefix) + "/availability";
                doc["payload_on"] = "1";
                doc["payload_off"] = "0";
                JsonArray ids = doc["device"]["identifiers"].createNestedArray();
                ids.add(cfg.deviceName);
                doc["device"]["name"] = "Smart Socket";
                size_t n = serializeJson(doc, payload, sizeof(payload));
                snprintf(topic, sizeof(topic), "homeassistant/binary_sensor/%s/input_%d/config", cfg.deviceName, in.id);
                _mqtt->publish(topic, reinterpret_cast<const uint8_t*>(payload), n, true);
            }
        } else {
            // Analog sensor
            { DynamicJsonDocument doc(256);
                char nameBuf[32];
                snprintf(nameBuf, sizeof(nameBuf), "Input %d", in.id);
                doc["name"] = nameBuf;
                char uidBuf[48];
                snprintf(uidBuf, sizeof(uidBuf), "%s_input_%d", cfg.deviceName, in.id);
                doc["unique_id"] = uidBuf;
                char stateBuf[64];
                snprintf(stateBuf, sizeof(stateBuf), "%s/input/%d/state", cfg.mqttPrefix, in.id);
                doc["state_topic"] = stateBuf;
                doc["availability_topic"] = String(cfg.mqttPrefix) + "/availability";
                JsonArray ids = doc["device"]["identifiers"].createNestedArray();
                ids.add(cfg.deviceName);
                doc["device"]["name"] = "Smart Socket";
                size_t n = serializeJson(doc, payload, sizeof(payload));
                snprintf(topic, sizeof(topic), "homeassistant/sensor/%s/input_%d/config", cfg.deviceName, in.id);
                _mqtt->publish(topic, reinterpret_cast<const uint8_t*>(payload), n, true);
            }
        }
    }
}

void MqttSmartHome::publishState(const AppConfig& cfg, RuntimeStatus& st,
                                 double totalWh, const SensorReadings& sens)
{
    if (_mqtt == nullptr || !_mqtt->connected()) return;

    char buf[32];

    // Relay state
    snprintf(buf, sizeof(buf), "%s", st.relayOn ? "ON" : "OFF");
    snprintf(topicBuf, sizeof(topicBuf), "%s/state", cfg.mqttPrefix);
    _mqtt->publish(topicBuf, buf, true);

    // Availability
    publishAvailability(true);

    // Temperature
    if (sens.dhtValid) {
        snprintf(buf, sizeof(buf), "%.1f", sens.tempC);
        snprintf(topicBuf, sizeof(topicBuf), "%s/temperature", cfg.mqttPrefix);
        _mqtt->publish(topicBuf, buf, true);

        // Humidity
        snprintf(buf, sizeof(buf), "%.0f", sens.humidity);
        snprintf(topicBuf, sizeof(topicBuf), "%s/humidity", cfg.mqttPrefix);
        _mqtt->publish(topicBuf, buf, true);
    }

    // Voltage
    snprintf(buf, sizeof(buf), "%.1f", sens.voltageV);
    snprintf(topicBuf, sizeof(topicBuf), "%s/voltage", cfg.mqttPrefix);
    _mqtt->publish(topicBuf, buf, true);

    // Voltage alert
    snprintf(buf, sizeof(buf), "%d", sens.voltageAlert ? 1 : 0);
    snprintf(topicBuf, sizeof(topicBuf), "%s/voltage_alert", cfg.mqttPrefix);
    _mqtt->publish(topicBuf, buf, true);

    // Energy
    snprintf(buf, sizeof(buf), "%.2f", totalWh / 1000.0);
    snprintf(topicBuf, sizeof(topicBuf), "%s/energy", cfg.mqttPrefix);
    _mqtt->publish(topicBuf, buf, true);

    // Outage active
    snprintf(buf, sizeof(buf), "%d", st.outageBoostActive ? 1 : 0);
    snprintf(topicBuf, sizeof(topicBuf), "%s/outage_active", cfg.mqttPrefix);
    _mqtt->publish(topicBuf, buf, true);

    // Multi-relay states
    extern std::vector<RelayChannel> g_relays;
    for (const auto& r : g_relays) {
        if (!r.enabled) continue;
        snprintf(buf, sizeof(buf), "%s", r.isOn ? "ON" : "OFF");
        snprintf(topicBuf, sizeof(topicBuf), "%s/relay/%d/state", cfg.mqttPrefix, r.id);
        _mqtt->publish(topicBuf, buf, true);
    }

    // Input states
    extern std::vector<InputChannel> g_inputs;
    for (const auto& in : g_inputs) {
        if (!in.enabled) continue;
        if (in.mode == IN_DIGITAL_DIRECT || in.mode == IN_DIGITAL_LATCH) {
            snprintf(buf, sizeof(buf), "%d", in.latchedState ? 1 : 0);
        } else {
            snprintf(buf, sizeof(buf), "%.0f", in.currentValue);
        }
        snprintf(topicBuf, sizeof(topicBuf), "%s/input/%d/state", cfg.mqttPrefix, in.id);
        _mqtt->publish(topicBuf, buf, true);
    }
}

void MqttSmartHome::onMessage(const char* topic, const char* payload, unsigned int length) {
    if (_mqtt == nullptr || !_enabled || _cfg == nullptr || _st == nullptr || _io == nullptr) {
        return;
    }

    char topicBuf2[96];
    snprintf(topicBuf2, sizeof(topicBuf2), "%s/set", _cfg->mqttPrefix);
    if (strcmp(topic, topicBuf2) == 0) {
        char pl[16];
        unsigned int cpylen = (length < sizeof(pl) - 1) ? length : (sizeof(pl) - 1);
        memcpy(pl, payload, cpylen);
        pl[cpylen] = '\0';
        handleSetCommand(pl);
        return;
    }

    snprintf(topicBuf2, sizeof(topicBuf2), "%s/thermostat/set_temp", _cfg->mqttPrefix);
    if (strcmp(topic, topicBuf2) == 0) {
        char pl[16];
        unsigned int cpylen = (length < sizeof(pl) - 1) ? length : (sizeof(pl) - 1);
        memcpy(pl, payload, cpylen);
        pl[cpylen] = '\0';
        handleSetTemp(pl);
        return;
    }

    // Multi-relay: <prefix>/relay/<id>/set
    char prefixBuf[64];
    snprintf(prefixBuf, sizeof(prefixBuf), "%s/relay/", _cfg->mqttPrefix);
    size_t prefixLen = strlen(prefixBuf);
    if (strncmp(topic, prefixBuf, prefixLen) == 0) {
        const char* rest = topic + prefixLen;
        const char* slash = strchr(rest, '/');
        if (slash != nullptr && strcmp(slash, "/set") == 0) {
            int relayId = atoi(rest);
            char pl[16];
            unsigned int cpylen = (length < sizeof(pl) - 1) ? length : (sizeof(pl) - 1);
            memcpy(pl, payload, cpylen);
            pl[cpylen] = '\0';

            extern std::vector<RelayChannel> g_relays;
            for (auto& r : g_relays) {
                if (r.id == relayId) {
                    if (strcmp(pl, "ON") == 0) {
                        r.manualOverrideActive = true;
                        r.manualOverrideOn = true;
                    } else if (strcmp(pl, "OFF") == 0) {
                        r.manualOverrideActive = true;
                        r.manualOverrideOn = false;
                    } else if (strcmp(pl, "AUTO") == 0) {
                        r.manualOverrideActive = false;
                    } else if (strcmp(pl, "TOGGLE") == 0) {
                        r.manualOverrideActive = true;
                        r.manualOverrideOn = !r.isOn;
                    }
                    break;
                }
            }
        }
    }
}

void MqttSmartHome::handleSetCommand(const char* payload) {
    if (_st == nullptr || _io == nullptr || _cfg == nullptr) return;

    _st->manualOverrideActive = true;

    if (strcmp(payload, "ON") == 0) {
        _st->manualOverrideOn = true;
        _io->setRelayPhysical(true, *_cfg);
    } else if (strcmp(payload, "OFF") == 0) {
        _st->manualOverrideOn = false;
        _io->setRelayPhysical(false, *_cfg);
    } else if (strcmp(payload, "AUTO") == 0) {
        _st->manualOverrideActive = false;
    }
}

void MqttSmartHome::handleSetTemp(const char* payload) {
    if (_st == nullptr || _cfg == nullptr) return;
    float newTemp = atof(payload);
    if (newTemp > 0.0f) {
        _st->effectiveTargetTempC = newTemp;
        _st->manualOverrideActive = true;
        _st->manualOverrideOn = true;
    }
}
