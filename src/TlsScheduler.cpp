#include "TlsScheduler.h"

TlsScheduler::TlsScheduler() : _busy(false) {}

bool TlsScheduler::canStartRequest() const {
    return !_busy && WiFi.status() == WL_CONNECTED && ESP.getFreeHeap() >= 20000;
}

bool TlsScheduler::acquire() {
    if (!canStartRequest()) {
        return false;
    }
    _busy = true;
    return true;
}

void TlsScheduler::release() {
    _client.stop();
    _busy = false;
}

WiFiClientSecure& TlsScheduler::client() {
    _client.setInsecure();
    _client.setTimeout(4500);
    if (ESP.getFreeHeap() >= 20000) {
        _client.setBufferSizes(4096, 1024);
    }
    return _client;
}
