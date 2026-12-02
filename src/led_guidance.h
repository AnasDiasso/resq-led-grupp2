#pragma once
#include <stdint.h>

enum class LedSignal {
    OFF,
    CROSS,   // röd lysdiod: larm
    LEFT,    // grön lysdiod (bara testmenyn: l)
    RIGHT,   // gul lysdiod (bara testmenyn: r)
    GREEN,   // grön lysdiod: ta den här vägen (trapphus/hall: upp eller höger)
    YELLOW   // gul lysdiod: ta inte den här vägen (trapphus/hall: ner eller vänster), eller noden saknas
};

class LedGuidance {
public:
    void begin();
    void setSignal(LedSignal signal);
    LedSignal current() const { return last; }   // senast tända signal (för test)

    // Servo med en vågrät lampa (hallnoderna 7, 10, 12). Anropas efter begin(). Första gången den slås på
    // startas LEDC (50 Hz) på servopinnen, och servon ställs i mitten. På övriga noder anropas den med false.
    void enableServo(bool on);
    // Senast satta pulsbredd i mikrosekunder, 0 = servon av (för test).
    uint16_t servoUs() const { return servoOn ? servoPulseUs : 0; }

private:
    LedSignal last = LedSignal::OFF;
    bool servoOn = false;
    bool servoStarted = false;      // LEDC konfigurerad
    uint16_t servoPulseUs = 0;
    void setServoUs(uint16_t us);
};
