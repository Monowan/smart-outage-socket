#ifndef RULEENGINE_H
#define RULEENGINE_H

#include "DataModels.h"
#include <stddef.h>

struct RuleEvalContext {
    float tempC;
    float humidity;
    bool dhtValid;
    float voltageV;
    bool powerAvailableNow;
    uint16_t minuteOfDay;
    const InputChannel* inputs;
    size_t inputCount;
    const RelayChannel* relays;
    size_t relayCount;
};

// Отримати значення джерела за типом та індексом
float getSourceValue(RuleSourceType type, uint8_t index, const RuleEvalContext& ctx, bool& valid);

// Обчислити одну умову з гістерезисом
bool evalCondition(RuleSourceType srcType, uint8_t srcIndex, RuleOp op,
                   float val, float valHigh, float hysteresis,
                   const RuleEvalContext& ctx, bool prevState);

// Головна функція: обчислити правило і повернути рішення
ModuleDecision evaluateRule(RelayRule& rule, const RuleEvalContext& ctx, bool& outRequestToggle);

#endif // RULEENGINE_H
