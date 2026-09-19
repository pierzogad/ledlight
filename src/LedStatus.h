#ifndef _LED_STATUS_INCUDED_
#define _LED_STATUS_INCUDED_

#include <Arduino.h>

enum LedAction {
    LED_ACTION_SKIP,
    LED_ACTION_PULSE,
    LED_ACTION_ON_LOCAL,
    LED_ACTION_ON_REMOTE,
    LED_ACTION_OFF_LOCAL,
    LED_ACTION_OFF_REMOTE,
    LED_ACTION_ON_TOY,
    LED_ACTION_OFF_TOY
};

struct LedStats {
    bool on;
    bool remote;
    bool local;
    unsigned left; 
};

class LedStatus{
private:
    unsigned long activeFrom;
    unsigned long nextCheck;
    unsigned long nextEffect;
    int remoteState;
    int localState;
    int localInitiated;
    unsigned long pulseTime = 700;
    unsigned long onTime = 30000;
    unsigned long onEffectBase = 5000;
    unsigned long onEffectDiff = 10000;
    unsigned long offEffect = 150000;
    LedAction nextAction = LED_ACTION_SKIP;
    LedStats stats;

public:
    LedStatus();
    LedAction check(int local, int remote);
    const LedStats & getStats();
    void refresh();
};

LedStatus::LedStatus() {
    activeFrom = 0;
    nextCheck = 0;
    remoteState = 0;
    localState = 0;
    localInitiated = -1;
}

void LedStatus::refresh() {
    nextAction = localInitiated ? LED_ACTION_ON_LOCAL : LED_ACTION_ON_REMOTE;
}

LedAction LedStatus::check(int local, int remote) {
    LedAction ret = LED_ACTION_SKIP;
    if (local != localState || remote != remoteState) {
        if (local != localState) {
            if (local) {
                if (!activeFrom) {
                    activeFrom = millis();
                    localInitiated = 1;
                    nextEffect = activeFrom + onEffectBase + (rand() % onEffectDiff);
                    ret = LED_ACTION_ON_LOCAL;
                }
            }
        } else {
            if (remote) {
                if (!activeFrom) {
                    activeFrom = millis();
                    localInitiated = 0;
                    nextEffect = activeFrom + onEffectBase + (rand() % onEffectDiff);
                    ret = LED_ACTION_ON_REMOTE;
                }
            }
        }
        localState = local;
        remoteState = remote;
        if (activeFrom) {
            activeFrom = millis();
        }
        if (ret != LED_ACTION_SKIP) {
            nextAction = LED_ACTION_SKIP;
            return ret;
        }
    }
    if (nextAction != LED_ACTION_SKIP) {
        ret = nextAction;
        nextAction = LED_ACTION_SKIP;
        activeFrom = millis();
        return ret;
    }

    unsigned long now = millis();
    if (now < nextCheck) {
        return LED_ACTION_SKIP;
    }
    nextCheck = now + 1000;
    if (local || remote ) {
        activeFrom = millis();
    }

    if (activeFrom) {
        if (now > (activeFrom + onTime)) {
            activeFrom = 0;
            nextEffect = now + offEffect;
            return localInitiated ? LED_ACTION_OFF_LOCAL : LED_ACTION_OFF_REMOTE;
        }
        if (now > nextEffect) {
            nextEffect = now + onEffectBase + (rand() % onEffectDiff);
            return LED_ACTION_ON_TOY;
        }
    } else {
        if (now > offEffect) {
            nextEffect = now + offEffect;
            return LED_ACTION_OFF_TOY;
        }
    }
    return LED_ACTION_SKIP;
}

const LedStats & LedStatus::getStats() {
    stats.on = activeFrom;
    stats.local = localState;
    stats.remote = remoteState;
    stats.left = activeFrom ? ((activeFrom + onTime - millis()) / 1000UL) : 0;
    return stats;
}

#endif