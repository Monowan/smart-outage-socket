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

PlatTlsClient& TlsScheduler::client() {
    platTlsTune(_client);
    return _client;
}
