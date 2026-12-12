#ifndef TLSSCHEDULER_H
#define TLSSCHEDULER_H

#include <Arduino.h>
#include "PlatformCompat.h"

class TlsScheduler {
public:
    TlsScheduler();

    // Можна ли починати HTTPS-зараз: не зайнято, WiFi підключено, достатньо пам'яті.
    bool canStartRequest() const;

    // Зайняти єдиний TLS-клієнт. Повертає false, якщо вже зайнято або умови несприятливі.
    bool acquire();

    // Звільнити клієнта (закриває з'єднання).
    void release();

    // Отримати посилання на клієнт (перед використанням потрібно acquire()).
    // Налаштовує setInsecure(), setTimeout(4500), setBufferSizes(4096, 1024) [ESP8266].
    PlatTlsClient& client();

    bool isBusy() const { return _busy; }

private:
    PlatTlsClient _client;
    volatile bool _busy;
};

#endif // TLSSCHEDULER_H
