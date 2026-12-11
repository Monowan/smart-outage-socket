#include "RuleEngine.h"
#include <math.h>

float getSourceValue(RuleSourceType type, uint8_t index, const RuleEvalContext& ctx, bool& valid) {
    valid = true;
    switch (type) {
        case SRC_TEMP_C:
            if (!ctx.dhtValid) { valid = false; return 0.0f; }
            return ctx.tempC;
        case SRC_HUMIDITY:
            if (!ctx.dhtValid) { valid = false; return 0.0f; }
            return ctx.humidity;
        case SRC_VOLTAGE_V:
            return ctx.voltageV;
        case SRC_INPUT_VAL:
            if (index < ctx.inputCount) {
                return ctx.inputs[index].currentValue;
            }
            valid = false;
            return 0.0f;
        case SRC_RELAY_STATE:
            if (index < ctx.relayCount) {
                return ctx.relays[index].isOn ? 1.0f : 0.0f;
            }
            valid = false;
            return 0.0f;
        case SRC_OUTAGE_POWER:
            return ctx.powerAvailableNow ? 1.0f : 0.0f;
        case SRC_LOCAL_MINUTE:
            return (float)ctx.minuteOfDay;
        default:
            valid = false;
            return 0.0f;
    }
}

bool evalCondition(RuleSourceType srcType, uint8_t srcIndex, RuleOp op,
                   float val, float valHigh, float hysteresis,
                   const RuleEvalContext& ctx, bool prevState) {
    bool valid;
    float src = getSourceValue(srcType, srcIndex, ctx, valid);
    if (!valid) return false;

    switch (op) {
        case OP_GT:
            if (prevState) {
                return src > (val - hysteresis);
            }
            return src > val;
        case OP_GTE:
            if (prevState) {
                return src >= (val - hysteresis);
            }
            return src >= val;
        case OP_LT:
            if (prevState) {
                return src < (val + hysteresis);
            }
            return src < val;
        case OP_LTE:
            if (prevState) {
                return src <= (val + hysteresis);
            }
            return src <= val;
        case OP_EQ:
            return fabsf(src - val) < 0.001f;
        case OP_NEQ:
            return fabsf(src - val) >= 0.001f;
        case OP_BETWEEN:
            return src >= val && src <= valHigh;
        case OP_RISING_EDGE:
            return src > 0.5f && !prevState;
        default:
            return false;
    }
}

ModuleDecision evaluateRule(RelayRule& rule, const RuleEvalContext& ctx, bool& outRequestToggle) {
    ModuleDecision dec;
    dec.action = ACTION_NEUTRAL;
    dec.priority = rule.priority;
    dec.relayOn = false;
    dec.tempC = ctx.tempC;
    dec.heating = false;
    dec.reason[0] = '\0';
    outRequestToggle = false;

    if (!rule.enabled) {
        return dec;
    }

    // Обчислюємо першу умову
    bool c1 = evalCondition(rule.src1Type, rule.src1Index, rule.op1,
                            rule.val1, rule.val1High, rule.hysteresis1,
                            ctx, rule.prevCondMatched);

    bool matched = c1;

    // Друга умова (якщо є)
    if (rule.hasSecondCond) {
        bool c2 = evalCondition(rule.src2Type, rule.src2Index, rule.op2,
                                rule.val2, rule.val2High, 0.0f,
                                ctx, rule.prevCondMatched);
        matched = rule.combineAnd ? (c1 && c2) : (c1 || c2);
    }

    // Toggle on edge
    if (rule.toggleTargetOnEdge) {
        if (matched && !rule.prevCondMatched) {
            outRequestToggle = true;
        }
        rule.prevCondMatched = matched;
        dec.action = ACTION_NEUTRAL;
        return dec;
    }

    // Збіг умови
    if (matched) {
        dec.action = rule.actionOnMatch;
        strlcpy(dec.reason, rule.name, sizeof(dec.reason));
    } else {
        // Інакше
        switch (rule.actionOnElse) {
            case ELSE_OFF:
                dec.action = ACTION_REQUEST_OFF;
                break;
            case ELSE_ON:
                dec.action = ACTION_REQUEST_ON;
                break;
            case ELSE_NEUTRAL:
            default:
                dec.action = ACTION_NEUTRAL;
                break;
        }
    }

    rule.prevCondMatched = matched;
    return dec;
}
