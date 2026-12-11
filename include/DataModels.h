#ifndef DATAMODELS_H
#define DATAMODELS_H

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <vector>

#define DEFAULT_OLED_ADDR 0x3C

typedef enum {
    SCENARIO_EARLIER_AND_BOOST = 0,
    SCENARIO_BOOST_ONLY = 1,
    SCENARIO_EARLIER_ONLY = 2,
    SCENARIO_MANUAL = 3,
    SCENARIO_START_EARLIER = 4,
    SCENARIO_OVERHEAT_BOOST = 5,
    SCENARIO_SKIP_USELESS = 6,
    SCENARIO_NOTIFY_ONLY = 7
} OutageScenario;

typedef struct {
    int startMin;   // 0..1439
    int endMin;     // 0..1439
} ScheduleEntry;

typedef struct {
    char wifiSsid[8];
    char wifiPass[8];
    char apPass[8];
    char deviceName[12];
    char tzString[28];
    char ntpServer1[14];
    char ntpServer2[16];
    int  ntpSyncIntervalMin;
    bool relayActiveLow;
    int  powerRestoreMode;
    int  minSwitchSec;
    int  ratedPowerWatts;
    float maxSafeTempC;
    int  dhtType;
    float tempOffsetC;
    float humOffset;
    float voltCalibFactor;
    float voltMinV;
    float voltMaxV;
    bool voltProtectEnabled;
    float targetTempC;
    float hysteresisC;
    int  safetyMarginPct;
    float boostDeltaC;
    int  outageProvider;
    char outageRegion[3];
    char outageDso[4];
    char outageQueue[4];
    char outageCustomUrl[1];
    char mqttPrefix[1];
    bool mqttEnabled;
    char mqttServer[32];
    bool tgEnabled;
    char tgToken[64];
    char tgChatId[16];
    bool oledEnabled;
    int  oledAddr;
    int  oledTimeoutSec;
    bool oledAutoRotate;
    bool dhtEnabled;
    bool outageEnabled;
    int  outageScenario;
    bool thermostatEnabled;
    bool schedulesEnabled;
    int  mqttPort;
    ScheduleEntry schedules[8];
} AppConfig;

typedef struct {
    uint16_t elapsedMin;
    float tempC;
} CalibPoint;

typedef struct {
    bool calibrated;
    float heatingRateCPerMin;
    float coolingRateCPerMin;
    float lagMinutes;
    CalibPoint points[20];
    uint8_t pointCount;
    uint32_t lastCalibEpoch;
} ThermalModel;

typedef struct {
    AppConfig config;
    ThermalModel thermal;
    bool lastRelayOn;
    double totalWh;
} AppContext;

typedef enum {
    ACTION_NEUTRAL = 0,
    ACTION_REQUEST_ON = 1,
    ACTION_REQUEST_OFF = 2,
    ACTION_FORCE_OFF = 3
} RelayAction;

typedef struct {
    RelayAction action;
    uint8_t priority;
    bool relayOn;
    float tempC;
    bool heating;
    char reason[16];
} ModuleDecision;

typedef enum {
    PWR_ON = 0,
    PWR_OFF = 1,
    PWR_POSSIBLE = 2,
    PWR_UNKNOWN = 3
} OutagePowerState;

typedef struct {
    bool validToday;
    bool validTomorrow;
    int8_t today[48];    // півгодинні комірки сьогодні (0..47)
    int8_t tomorrow[48]; // півгодинні комірки завтра (0..47)
    char lastError[8];
} OutageData;

typedef enum {
    CALIB_IDLE = 0,
    CALIB_HEATING = 1,
    CALIB_COOLING = 2,
    CALIB_ERROR = 3,
    CALIB_DONE = 4
} CalibPhase;

typedef struct {
    bool relayOn;
    bool apModeActive;
    CalibPhase calibPhase;
    uint16_t calibElapsedMin;
    bool wifiConnected;
    char ipStr[7];
    int32_t rssi;
    uint32_t currentEpoch;
    bool timeSynced;
    uint32_t lastNtpSyncEpoch;
    bool manualOverrideActive;
    bool manualOverrideOn;
    bool outageBoostActive;
    bool outageConflictDetected;
    float effectiveTargetTempC;
    char advisorNote[12];
} RuntimeStatus;

typedef struct {
    bool dhtValid;
    uint8_t dhtFailCount;
    float tempC;
    float humidity;
    bool voltageAlert;
    uint32_t voltageOutOfRangeSinceMs;
    float rawAdcVolt;
    float voltageV;
    uint16_t rawAdcValue;
} SensorReadings;

// ============================================================
// 14B-1: Мультиреле, входи, правила-залежності
// ============================================================

struct RelayChannel {
    uint8_t id;
    char name[24];
    int8_t gpioPin;
    bool activeLow;
    bool enabled;
    bool manualOverrideActive;
    bool manualOverrideOn;
    bool useThermostat;
    bool useTimer;
    bool useSchedule;
    bool useOptimalStart;
    bool useOutageAdvisor;
    bool useVoltProtect;
    uint16_t minSwitchSec;
    uint16_t ratedPowerWatts;
    bool isOn;
    uint32_t lastSwitchMs;
    char reason[24];
    double totalWh;
    uint32_t onSecondsToday;
};

enum InputMode : uint8_t {
    IN_DIGITAL_DIRECT = 0,
    IN_DIGITAL_LATCH = 1,
    IN_ANALOG_RAW = 2,
    IN_ANALOG_SCALED = 3
};

struct InputChannel {
    uint8_t id;
    char name[24];
    int8_t gpioPin;
    bool enabled;
    bool pullup;
    bool invert;
    InputMode mode;
    uint16_t debounceMs;
    float scale;
    float offset;
    float currentValue;
    bool latchedState;
    bool lastRawState;
    uint32_t lastEdgeMs;
    bool justChanged;
};

enum RuleSourceType : uint8_t {
    SRC_TEMP_C = 0,
    SRC_HUMIDITY = 1,
    SRC_VOLTAGE_V = 2,
    SRC_INPUT_VAL = 3,
    SRC_RELAY_STATE = 4,
    SRC_OUTAGE_POWER = 5,
    SRC_LOCAL_MINUTE = 6
};

enum RuleOp : uint8_t {
    OP_GT = 0,
    OP_GTE,
    OP_LT,
    OP_LTE,
    OP_EQ,
    OP_NEQ,
    OP_BETWEEN,
    OP_RISING_EDGE
};

enum RuleElseAction : uint8_t {
    ELSE_NEUTRAL = 0,
    ELSE_OFF = 1,
    ELSE_ON = 2
};

struct RelayRule {
    uint8_t id;
    char name[24];
    bool enabled;
    uint8_t targetRelayId;
    uint8_t priority;
    RuleSourceType src1Type;
    uint8_t src1Index;
    RuleOp op1;
    float val1;
    float val1High;
    float hysteresis1;
    bool hasSecondCond;
    bool combineAnd;
    RuleSourceType src2Type;
    uint8_t src2Index;
    RuleOp op2;
    float val2;
    float val2High;
    RelayAction actionOnMatch;
    bool toggleTargetOnEdge;
    RuleElseAction actionOnElse;
    bool activeState;
    bool prevCondMatched;
};

typedef struct {
    bool enabled;
    bool isCountdown;
    uint32_t remainingSec;
    bool targetOn;
    bool cyclic;
    uint16_t onMin;
    uint16_t offMin;
    bool currentPhaseOn;
    uint32_t phaseElapsedSec;
} TimerConfig;

typedef struct {
    bool enabled;
    uint8_t mode;       // 0 = timer/switch, 1 = thermostat
    uint8_t daysMask;   // bit 0 = понеділок, ..., bit 6 = неділя
    uint16_t startMin;  // 0..1439
    uint16_t endMin;    // 0..1439
    float targetTempC;  // цільова температура для режиму термостата
} ScheduleSlot;

#define HISTORY_CAPACITY 144  // 24 год з кроком 10 хв

typedef struct __attribute__((packed)) {
    uint32_t epoch;       // unix epoch
    int16_t tempX10;      // температура * 10
    uint8_t hum;          // вологість %
    uint16_t voltX10;     // напруга * 10
    uint8_t relayPct;     // відсоток часу реле увімкнено за інтервал
} HistoryPoint;

#endif // DATAMODELS_H
