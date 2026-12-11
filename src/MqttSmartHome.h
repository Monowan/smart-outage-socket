#ifndef MQTT_SMART_HOME_H
#define MQTT_SMART_HOME_H

#include <Arduino.h>
#include <PubSubClient.h>
#include "DataModels.h"

class SensorsManager;
class IOControls;
class NetworkManager;

class MqttSmartHome {
public:
    MqttSmartHome();
    ~MqttSmartHome();

    // Ініціалізація PubSubClient з MQTT-брокером.
    void begin(const AppConfig& cfg, RuntimeStatus& st, IOControls& ioCtrl);

    // Неблокуючий тик: перепідключення раз на 15000 мс, публікація стану раз на 10000 мс або при зміні реле.
    void tick(uint32_t nowMs, const AppConfig& cfg, RuntimeStatus& st, double totalWh,
              const SensorReadings& sens, IOControls& ioCtrl);

    // Обробник вхідних MQTT-команд (викликати з PubSubClient callback).
    void onMessage(const char* topic, const char* payload, unsigned int length);

    bool isConnected() const { return _connected; }
    bool isEnabled() const { return _enabled; }

private:
    PubSubClient* _mqtt;
    WiFiClient* _wifiClient;
    RuntimeStatus* _st = nullptr;
    IOControls* _io = nullptr;
    const AppConfig* _cfg = nullptr;
    const SensorReadings* _sens = nullptr;

    bool _enabled = false;
    bool _connected = false;
    bool _discoveryPublished = false;
    bool _lastRelayOn = false;
    uint32_t _lastConnectMs = 0;
    uint32_t _lastPublishMs = 0;
    uint32_t _lastReconnectMs = 0;
    char _clientId[16];

    void connectMqtt(const AppConfig& cfg);
    void publishDiscovery(const AppConfig& cfg);
    void publishState(const AppConfig& cfg, RuntimeStatus& st, double totalWh, const SensorReadings& sens);
    void publishAvailability(bool online);
    void handleSetCommand(const char* payload);
    void handleSetTemp(const char* payload);
    char topicBuf[96];
};

#endif // MQTT_SMART_HOME_H
