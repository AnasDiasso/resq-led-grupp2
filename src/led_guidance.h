#pragma once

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
private:
    LedSignal last = LedSignal::OFF;
};
