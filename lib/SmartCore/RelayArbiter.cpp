#include <string.h>
#include "RelayArbiter.h"

bool RelayArbiter::evaluate(const ModuleDecision* decisions, size_t count,
                            bool currentRelayOn, uint32_t nowMs,
                            uint32_t lastSwitchMs, uint16_t minSwitchSec,
                            bool forceIgnoreAntiChatter,
                            char* outReason, size_t reasonLen)
{
    // Крок 1: перевірити ACTION_FORCE_OFF — безуумно перемагає все
    for (size_t i = 0; i < count; i++) {
        if (decisions[i].action == ACTION_FORCE_OFF) {
            if (outReason != nullptr && reasonLen > 0) {
                strncpy(outReason, decisions[i].reason, reasonLen - 1);
                outReason[reasonLen - 1] = '\0';
            }
            return false;
        }
    }

    // Крок 2: знайти рішення з максимальним пріоритетом серед non-NEUTRAL
    size_t bestIdx = count;
    int8_t bestPriority = -1;
    bool bestIsOff = false;

    for (size_t i = 0; i < count; i++) {
        if (decisions[i].action == ACTION_NEUTRAL) {
            continue;
        }
        if ((int8_t)decisions[i].priority > bestPriority) {
            bestPriority = (int8_t)decisions[i].priority;
            bestIdx = i;
            bestIsOff = (decisions[i].action == ACTION_REQUEST_OFF);
        } else if ((int8_t)decisions[i].priority == bestPriority && bestIdx < count) {
            // При рівному пріоритеті ACTION_REQUEST_OFF безпечніше за ACTION_REQUEST_ON
            bool curIsOff = (decisions[i].action == ACTION_REQUEST_OFF);
            if (curIsOff && !bestIsOff) {
                bestIdx = i;
                bestIsOff = true;
            }
        }
    }

    // Крок 3: всі NEUTRAL -> ціль false, reason = "IDLE"
    if (bestIdx == count) {
        if (outReason != nullptr && reasonLen > 0) {
            strncpy(outReason, "IDLE", reasonLen - 1);
            outReason[reasonLen - 1] = '\0';
        }
        return false;
    }

    // Крок 4: ціль з найвищим пріоритетом
    bool targetOn = (decisions[bestIdx].action == ACTION_REQUEST_ON);

    if (outReason != nullptr && reasonLen > 0) {
        strncpy(outReason, decisions[bestIdx].reason, reasonLen - 1);
        outReason[reasonLen - 1] = '\0';
    }

    // Крок 5: анти-дребезг реле
    if (targetOn != currentRelayOn && !forceIgnoreAntiChatter) {
        uint32_t lockMs = (uint32_t)minSwitchSec * 1000UL;
        if (nowMs - lastSwitchMs < lockMs) {
            if (outReason != nullptr && reasonLen > 0) {
                strncpy(outReason, "WAIT_LOCK", reasonLen - 1);
                outReason[reasonLen - 1] = '\0';
            }
            return currentRelayOn;
        }
    }

    return targetOn;
}
