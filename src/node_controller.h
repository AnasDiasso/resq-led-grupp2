#pragma once
#include <stdint.h>
#include "led_guidance.h"
#include "radio.h"
#include "topology.h"
#include "mmwave_presence.h"
#include "node_messaging.h"
#include "people_counter.h"

enum class NodeMode {
    STARTUP,
    NORMAL,
    ALARM,
    EVACUATION,
    ERROR
};

// Tekniska fel som andra moduler kan rapportera till NodeController (en bit per fel i errorMask).
enum class NodeFault : uint8_t {
    UNKNOWN_NODE_ID = 0,    // nodens ID saknas i topology.json (selfIdx < 0)
    RADIO           = 1,    // reserverad: t.ex. sändning via ESP-NOW misslyckas (inte inkopplad än)
    MMWAVE          = 2,    // reserverad: mmWave-sensorn slutar svara (inte inkopplad än)
};

class NodeController {
public:
    void setRadio(IRadio *r) { radio = r; messaging.setRadio(r); }   // utan radio fungerar noden lokalt (simulering via Serial)
    void begin(uint8_t nodeId);
    void update();
    void setMode(NodeMode newMode);
    NodeMode getMode() const;
    const char* modeToString(NodeMode mode) const;
    uint32_t modeEntries(NodeMode mode) const { return modeCount[(int)mode]; }   // antal gånger noden gått in i tillståndet

    // Tekniska fel: ERROR har högst prioritet. När sista felet återställs blir det EVACUATION eller NORMAL.
    void reportError(NodeFault fault);
    void clearError(NodeFault fault);
    bool hasError() const { return errorMask != 0; }

    void onButtonPressed();                      // larma eller stäng av eget larm (public för test)
    LedSignal signal() const { return ledGuidance.current(); }
    uint16_t servoUs() const { return ledGuidance.servoUs(); }   // servons pulsbredd, 0 = ingen servo (för test)

    // Hallnoderna 7, 10 och 12 har en vågrät lampa på en servo. Styrs av NODE_ID, så samma kod går på alla kort.
    static bool hasServo(uint8_t id) { return id == 7 || id == 10 || id == 12; }
    uint32_t alarms() const { return alarmMask; }
    uint32_t lost() const { return lostMask; }   // bit k = nod k har tappats på radion (för test)

    bool hasRecentMotion() const {
        return recentMotion;
    }

private:
    NodeMode currentMode = NodeMode::STARTUP;
    uint32_t modeCount[5] = {0};        // en räknare per NodeMode (för test och felsökning)
    bool     initDone = false;          // sätts vid första update() efter begin()
    uint32_t errorMask = 0;             // bit = (int)NodeFault
    LedGuidance ledGuidance;
    IRadio *radio = nullptr;

    // Utrymningsvägar
    int      selfIdx = -1;               // index i topologin, -1 = nodens ID finns inte i topology.json
    uint32_t alarmMask = 0;              // bit k = nod med index k larmar
    uint32_t alarmUntil[TOPO_N] = {0};   // när larmet från nod k löper ut (millis)
    uint32_t lostMask = 0;               // bit k = nod k hördes förut men har tappats: vägen går inte där

    // Eget larm
    enum class Own { NONE, ALARMING, CANCELING };
    Own      own = Own::NONE;
    bool     unavailable = false;   // noden saknas (borttagen i simulatorn): visa gult, knappen gör inget
    uint32_t lastAnnounce = 0;
    uint32_t lastToggle = 0;
    int      cancelToggles = 0;
    bool     xOn = false;
    uint32_t cancelResendAt = 0;
    bool     cancelResendPending = false;

    // Knapp
    bool     lastRaw = true;
    bool     stable = true;
    uint32_t changedAt = 0;

    // Serial-kommandon
    char     capCmd = 0;
    uint32_t capValue = 0;
    bool     capHasDigit = false;
    uint32_t capLastMs = 0;

    // Närvarodetektering
    bool recentMotion = false;

    // Statusmeddelanden till andra noder och servern (tomt/upptaget, aktiv/fel, personantal)
    NodeMessaging messaging;

    // Personräknare (två laserstrålar). Antalet skickas som PASSAGE_STATUS.
    PeopleCounter peopleCounter;

    void setAlarm(int idx, bool on, uint32_t now);
    void updateState();                 // räknar fram tillståndet ur fel, larm och uppstart
    void applyRoute();
    void show(LedSignal sig);
    void printHello();
    void handleRadio(uint32_t now);
    void handlePeers();
    void expireAlarms(uint32_t now);
    void updateOwn(uint32_t now);
    void finishCapture();
    void printStatus();
    void handleChar(char c);
};
