#include <Arduino.h>
#include "ConfigManager.h"
#include "SensorsManager.h"
#include "IOControls.h"
#include "NetworkManager.h"
#include "HistoryLogger.h"
#include "WebServerManager.h"
#include "OledDisplay.h"
#include "MqttSmartHome.h"
#include "TelegramBotModule.h"
#include "TlsScheduler.h"
#include "OutageMonitor.h"
#include "ThermalCalibrator.h"
#include "LogicModules.h"
#include "OutageAdvisor.h"
#include "RelayArbiter.h"
#include "DataModels.h"
#include "RuleEngine.h"
#include <vector>

// Глобальні екземпляри модулів
AppContext g_ctx;
SensorsManager sensors;
SensorReadings readings;
IOControls io;
RuntimeStatus runtime;
NetworkManager net;
HistoryLogger history;
WebServerManager web;
OledDisplay oled;
TlsScheduler tls;
OutageMonitor outageMonitor;
MqttSmartHome mqtt;
TelegramBotModule telegram;

// 14B-2: Динамічні канали
std::vector<RelayChannel> g_relays;
std::vector<InputChannel> g_inputs;
std::vector<RelayRule> g_rules;

// Тимчасова конфігурація таймеру та розкладу (не у AppContext, щоб не змінювати DataModels.h)
static TimerConfig g_timerCfg;
static ScheduleSlot g_scheduleSlots[8];

// Статичні змінні стану між ітераціями loop()
static uint32_t g_lastDecisionMs = 0;
static uint32_t g_lastSwitchMs = 0;
static uint32_t g_onSecondsToday = 0;
static uint32_t g_freeHeap = 0;
static uint32_t g_minFreeHeap = UINT32_MAX;
static bool g_lastRelayState = false;
static bool g_lastOutageBoost = false;
static bool g_lastVoltageAlert = false;

void setup() {
    Serial.begin(115200);
    Serial.println(F("\n[BOOT] Smart Outage Socket"));

    // 1) Завантаження конфігурації та стану з LittleFS
    ConfigManager::begin(g_ctx);

    // 2) Застосування powerRestoreMode
    switch (g_ctx.config.powerRestoreMode) {
        case 0:
            // OFF — реле вимкнено
            runtime.relayOn = false;
            runtime.manualOverrideActive = false;
            runtime.manualOverrideOn = false;
            break;
        case 1:
            // Ручний увімк — override активний, реле увімкнено
            runtime.manualOverrideActive = true;
            runtime.manualOverrideOn = true;
            runtime.relayOn = true;
            break;
        case 2:
            // Відновити стан реле із збереженого /state.json
            runtime.relayOn = g_ctx.lastRelayOn;
            runtime.manualOverrideActive = false;
            runtime.manualOverrideOn = g_ctx.lastRelayOn;
            break;
        default:
            runtime.relayOn = false;
            runtime.manualOverrideActive = false;
            runtime.manualOverrideOn = false;
            break;
    }

    // 3) Ініціалізація гарячого таймеру та розкладу з конфігу
    memset(&g_timerCfg, 0, sizeof(g_timerCfg));
    g_timerCfg.enabled = false;
    for (int i = 0; i < 8; i++) {
        g_scheduleSlots[i].enabled = true;
        g_scheduleSlots[i].mode = 0;          // 0 = таймер/вмикач, 1 = термостат
        g_scheduleSlots[i].daysMask = 0x7F;   // всі дні тижня
        g_scheduleSlots[i].startMin = g_ctx.config.schedules[i].startMin;
        g_scheduleSlots[i].endMin   = g_ctx.config.schedules[i].endMin;
        g_scheduleSlots[i].targetTempC = g_ctx.config.targetTempC;
    }

    // 4) Ініціалізація всіх модулів
    io.begin(g_ctx.config);
    sensors.begin(g_ctx.config, readings);
    oled.begin(g_ctx.config);
    history.begin();
    net.begin(g_ctx.config);
    web.begin(g_ctx, sensors, readings, io, runtime, net, history);
    outageMonitor.begin(tls, g_ctx.config);
    mqtt.begin(g_ctx.config, runtime, io);
    telegram.begin(g_ctx.config, tls);

    // 14B-2: Завантаження динамічних каналів
    ConfigManager::loadAutomation(g_relays, g_inputs, g_rules);
    io.initDynamicChannels(g_relays, g_inputs, g_ctx.config);

    // Початковий стан реле
    io.setRelayPhysical(runtime.relayOn, g_ctx.config);
    g_lastRelayState = runtime.relayOn;
    g_lastSwitchMs = millis();

    Serial.println(F("[BOOT] Готово"));
}

void loop() {
    uint32_t nowMs = millis();

    // ─────────────────────────────────────────
    // 1) Опитування кнопки
    // ─────────────────────────────────────────
    ButtonEvent btn = io.pollButton(nowMs);

    if (btn == BTN_DOUBLE_PRESS) {
        oled.nextPage(nowMs);
        oled.wakeUp(nowMs);
    } else if (btn == BTN_SHORT_PRESS) {
        oled.wakeUp(nowMs);
        if (runtime.manualOverrideActive) {
            // Перемикаємо ON <-> OFF
            runtime.manualOverrideOn = !runtime.manualOverrideOn;
        } else {
            // Увійти в ручний override (uвімк)
            runtime.manualOverrideActive = true;
            runtime.manualOverrideOn = true;
        }
    } else if (btn == BTN_LONG_3S) {
        // Перехід в Авто-режим
        runtime.manualOverrideActive = false;
        runtime.manualOverrideOn = false;
        oled.wakeUp(nowMs);
    } else if (btn == BTN_LONG_10S) {
        net.startManualAp(g_ctx.config, runtime);
        oled.wakeUp(nowMs);
    }

    // ─────────────────────────────────────────
    // 2) Датчики + динамічні входи
    // ─────────────────────────────────────────
    sensors.tick(nowMs, g_ctx.config, readings);
    io.pollDynamicInputs(nowMs, g_inputs, readings);

    // ─────────────────────────────────────────
    // 3) Мережа + веб-сервер (HTTP на кожній ітерації)
    // ─────────────────────────────────────────
    net.tick(nowMs, g_ctx.config, runtime);
    web.handleClient();

    // ─────────────────────────────────────────
    // 4) Раз на 1000 мс — логіка прийняття рішень
    // ─────────────────────────────────────────
    if (nowMs - g_lastDecisionMs >= 1000UL) {
        g_lastDecisionMs = nowMs;

        // Поточний час
        struct tm localTm;
        bool timeOk = net.getLocalTm(localTm);
        uint16_t minuteOfDay = 0;
        uint8_t wday = 0;
        if (timeOk) {
            minuteOfDay = (uint16_t)(localTm.tm_hour * 60 + localTm.tm_min);
            wday = (uint8_t)localTm.tm_wday; // 0=неділя, 1=понеділок, ...
        }

        // Скидання onSecondsToday опівночі
        if (timeOk && localTm.tm_hour == 0 && localTm.tm_min == 0 && localTm.tm_sec < 2) {
            g_onSecondsToday = 0;
        }

        // Збір рішень від 7 модулів
        ModuleDecision decisions[7];
        for (int i = 0; i < 7; i++) {
            decisions[i].action = ACTION_NEUTRAL;
            decisions[i].priority = 0;
            decisions[i].relayOn = false;
            decisions[i].tempC = readings.tempC;
            decisions[i].heating = false;
            memset(decisions[i].reason, 0, sizeof(decisions[i].reason));
        }

        // [0] Захист напруги (найвищий пріоритет)
        if (readings.voltageAlert) {
            decisions[0].action = ACTION_FORCE_OFF;
            decisions[0].priority = 100;
            decisions[0].relayOn = false;
            decisions[0].tempC = readings.tempC;
            strncpy(decisions[0].reason, "VOLT_ALERT", sizeof(decisions[0].reason) - 1);
        }

        // [1] Тепловий калібратор
        decisions[1] = ThermalCalibrator::tick(g_ctx.thermal, runtime,
                                               readings.tempC, readings.dhtValid,
                                               g_ctx.config.maxSafeTempC,
                                               nowMs / 1000, runtime.currentEpoch);

        // [2] Ручний override
        if (runtime.manualOverrideActive) {
            decisions[2].action = runtime.manualOverrideOn ? ACTION_REQUEST_ON : ACTION_REQUEST_OFF;
            decisions[2].priority = 60;
            decisions[2].relayOn = runtime.manualOverrideOn;
            decisions[2].tempC = readings.tempC;
            strncpy(decisions[2].reason, "MANUAL", sizeof(decisions[2].reason) - 1);
        }

        // [3] Таймер
        decisions[3] = TimerModule::tick(g_timerCfg, nowMs / 1000);

        // [4] OutageAdvisor
        const OutageData& outage = outageMonitor.getData();
        decisions[4] = OutageAdvisor::evaluate(g_ctx.config, outage, g_ctx.thermal,
                                               g_scheduleSlots, wday, minuteOfDay,
                                               readings.tempC, readings.dhtValid, runtime);

        // [5] Розклад
        ScheduleSlot activeSlot;
        int8_t slotIdx = -1;
        if (ScheduleModule::findActiveSlot(g_ctx.config.schedulesEnabled,
                                            g_scheduleSlots, wday, minuteOfDay,
                                            activeSlot, slotIdx)) {
            if (activeSlot.mode == 0) {
                decisions[5].action = ACTION_REQUEST_ON;
                decisions[5].priority = 30;
                decisions[5].relayOn = true;
                strncpy(decisions[5].reason, "SCHEDULE", sizeof(decisions[5].reason) - 1);
            } else if (activeSlot.mode == 1) {
                // Передаємо цільову температуру розкладу в термостат
                runtime.effectiveTargetTempC = activeSlot.targetTempC;
            }
        }

        // [6] Термостат
        decisions[6] = ThermostatModule::evaluate(
            g_ctx.config.thermostatEnabled,
            readings.tempC, readings.dhtValid,
            runtime.effectiveTargetTempC,
            g_ctx.config.hysteresisC,
            false, // coolingMode
            runtime.relayOn,
            g_ctx.config.maxSafeTempC);

        // Арбітр реле
        char reasonBuf[16];
        bool targetRelayOn = RelayArbiter::evaluate(decisions, 7, runtime.relayOn,
                                                    nowMs, g_lastSwitchMs,
                                                    (uint16_t)g_ctx.config.minSwitchSec,
                                                    false, reasonBuf, sizeof(reasonBuf));

        // Якщо стан реле змінився
        if (targetRelayOn != runtime.relayOn) {
            runtime.relayOn = targetRelayOn;
            io.setRelayPhysical(runtime.relayOn, g_ctx.config);
            g_lastSwitchMs = nowMs;
            g_lastRelayState = runtime.relayOn;
            ConfigManager::saveRuntimePersist(runtime.relayOn, g_ctx.totalWh);
            strncpy(runtime.advisorNote, reasonBuf, sizeof(runtime.advisorNote) - 1);
            runtime.advisorNote[sizeof(runtime.advisorNote) - 1] = '\0';
        }

        // 14B-2.3: Обробка динамічних реле
        RuleEvalContext ruleCtx;
        ruleCtx.tempC = readings.tempC;
        ruleCtx.humidity = readings.humidity;
        ruleCtx.dhtValid = readings.dhtValid;
        ruleCtx.voltageV = readings.voltageV;
        ruleCtx.powerAvailableNow = !runtime.outageConflictDetected;
        ruleCtx.minuteOfDay = minuteOfDay;
        ruleCtx.inputs = g_inputs.data();
        ruleCtx.inputCount = g_inputs.size();
        ruleCtx.relays = g_relays.data();
        ruleCtx.relayCount = g_relays.size();

        for (auto& r : g_relays) {
            if (!r.enabled) continue;

            // Збираємо рішення для цього реле
            ModuleDecision relayDecisions[8];
            int decCount = 0;

            // VoltProtect (найвищий пріоритет)
            if (r.useVoltProtect && readings.voltageAlert) {
                relayDecisions[decCount].action = ACTION_FORCE_OFF;
                relayDecisions[decCount].priority = 100;
                strlcpy(relayDecisions[decCount].reason, "VOLT", sizeof(relayDecisions[decCount].reason));
                decCount++;
            }

            // Manual override
            if (r.manualOverrideActive) {
                relayDecisions[decCount].action = r.manualOverrideOn ? ACTION_REQUEST_ON : ACTION_REQUEST_OFF;
                relayDecisions[decCount].priority = 60;
                strlcpy(relayDecisions[decCount].reason, "MAN", sizeof(relayDecisions[decCount].reason));
                decCount++;
            }

            // Правила з RuleEngine
            for (auto& rule : g_rules) {
                if (!rule.enabled || rule.targetRelayId != r.id) continue;
                bool toggle;
                ModuleDecision rd = evaluateRule(rule, ruleCtx, toggle);
                if (toggle) {
                    // T-тригер: перемикаємо стан реле
                    r.isOn = !r.isOn;
                    io.setRelayPinPhysical(r, r.isOn);
                }
                if (rd.action != ACTION_NEUTRAL) {
                    relayDecisions[decCount] = rd;
                    decCount++;
                    if (decCount >= 8) break;
                }
            }

            // Арбітр для цього реле
            if (decCount > 0) {
                char rReason[16];
                bool targetOn = RelayArbiter::evaluate(relayDecisions, decCount, r.isOn,
                                                       nowMs, r.lastSwitchMs,
                                                       r.minSwitchSec,
                                                       false, rReason, sizeof(rReason));
                if (targetOn != r.isOn) {
                    r.isOn = targetOn;
                    io.setRelayPinPhysical(r, r.isOn);
                    r.lastSwitchMs = nowMs;
                    strlcpy(r.reason, rReason, sizeof(r.reason));
                }
            }

            // Накопичення енергії
            if (r.isOn) {
                r.totalWh += (double)r.ratedPowerWatts / 3600.0;
                r.onSecondsToday++;
            }
        }

        // Синхронізація g_ctx.status.relayOn з relays[0]
        if (!g_relays.empty()) {
            runtime.relayOn = g_relays[0].isOn;
        }

        // Накопичення енергії та секунд роботи реле
        if (runtime.relayOn) {
            g_ctx.totalWh += (double)g_ctx.config.ratedPowerWatts / 3600.0;
            g_onSecondsToday++;
        }

        // Сповіщення Telegram про зміни тривог / світла
        if (readings.voltageAlert != g_lastVoltageAlert) {
            g_lastVoltageAlert = readings.voltageAlert;
            if (readings.voltageAlert) {
                char msg[96];
                snprintf(msg, sizeof(msg), "⚠️ Тривога напруги: %.1f V", readings.voltageV);
                telegram.queueMessage(msg, false);
            }
        }
        if (runtime.outageBoostActive != g_lastOutageBoost) {
            g_lastOutageBoost = runtime.outageBoostActive;
            if (runtime.outageBoostActive) {
                telegram.queueMessage("🔌 Блекаут — активовано буст опалення", false);
            }
        }

        // Оновлення heap статистики
        uint32_t fh = ESP.getFreeHeap();
        g_freeHeap = fh;
        if (fh < g_minFreeHeap) {
            g_minFreeHeap = fh;
        }
    }

    // ─────────────────────────────────────────
    // 5) Тік усіх модулів
    // ─────────────────────────────────────────
    history.tick(nowMs, runtime.currentEpoch, readings, runtime.relayOn);
    outageMonitor.tick(nowMs, runtime.timeSynced);
    oled.tick(nowMs, g_ctx.config, runtime, readings, history, outageMonitor.getData());
    mqtt.tick(nowMs, g_ctx.config, runtime, g_ctx.totalWh, readings, io);
    telegram.tick(nowMs, g_ctx.config, runtime, readings, io, tls, net);
    io.updateLed(nowMs, runtime, readings);

    yield();
}
