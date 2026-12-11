#ifndef RELAYARBITER_H
#define RELAYARBITER_H

#include <stdint.h>
#include <stddef.h>
#include "DataModels.h"

class RelayArbiter {
public:
    static bool evaluate(const ModuleDecision* decisions, size_t count,
                         bool currentRelayOn, uint32_t nowMs,
                         uint32_t lastSwitchMs, uint16_t minSwitchSec,
                         bool forceIgnoreAntiChatter,
                         char* outReason, size_t reasonLen);
};

#endif // RELAYARBITER_H
