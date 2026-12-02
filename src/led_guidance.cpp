#include <Arduino.h>
#include "led_guidance.h"

#ifdef ARDUINO
#include <driver/ledc.h>      // bara på ESP32. I datortesterna (host_test/) är servokoden tom.
#endif

// ---- Pinnar (ändra här om du kopplar om) ------------------------------
// Varje lampa: GPIO -> 220-330 ohm -> LED (långa benet) -> LED (korta benet) -> GND
static const uint8_t PIN_X     = 2;    // röd  = larm
static const uint8_t PIN_LEFT  = 23;   // grön = ta den här vägen (upp/höger)
static const uint8_t PIN_RIGHT = 22;   // gul  = ta inte den här vägen (ner/vänster), eller noden saknas

// ---- Servo (hallnoderna 7, 10, 12) --------------------------------------
// Signal på GPIO18 (GPIO2 är X-lampan). Servon matas med 5 V (VIN/USB), inte 3V3. Gemensam jord med kortet.
// Pekar lampan åt fel håll: byt SERVO_LEFT_US och SERVO_RIGHT_US.
#define RESQ_HW_ONLY __attribute__((unused))   // används bara på ESP32, inte i datortesterna
static const uint8_t  PIN_SERVO RESQ_HW_ONLY       = 18;
static const uint32_t SERVO_FREQ_HZ RESQ_HW_ONLY   = 50;      // 50 Hz
static const uint32_t SERVO_PERIOD_US  = 20000;   // 1 / 50 Hz
static const uint16_t SERVO_LEFT_US    = 500;     // ytterläge vänster
static const uint16_t SERVO_CENTER_US  = 1500;    // mitten
static const uint16_t SERVO_RIGHT_US   = 2500;    // ytterläge höger
// LEDC: LEDC_LOW_SPEED_MODE, LEDC_TIMER_0, LEDC_CHANNEL_0, 16 bitar, LEDC_AUTO_CLK.
// duty = pulsbredd * 65536 / 20000, så mitten (1500 µs) = 4915.
// -----------------------------------------------------------------------

RESQ_HW_ONLY static uint32_t servoDuty(uint16_t us) { return (uint32_t)us * 65536UL / SERVO_PERIOD_US; }

static bool servoHwStart() {
#ifdef ARDUINO
    ledc_timer_config_t timer = {};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.duty_resolution = LEDC_TIMER_16_BIT;
    timer.timer_num = LEDC_TIMER_0;
    timer.freq_hz = SERVO_FREQ_HZ;
    timer.clk_cfg = LEDC_AUTO_CLK;
    if (ledc_timer_config(&timer) != ESP_OK) return false;

    ledc_channel_config_t ch = {};
    ch.gpio_num = PIN_SERVO;
    ch.speed_mode = LEDC_LOW_SPEED_MODE;
    ch.channel = LEDC_CHANNEL_0;
    ch.intr_type = LEDC_INTR_DISABLE;
    ch.timer_sel = LEDC_TIMER_0;
    ch.duty = servoDuty(SERVO_CENTER_US);   // startvärde 4915
    ch.hpoint = 0;
    return ledc_channel_config(&ch) == ESP_OK;
#else
    return true;
#endif
}

static void servoHwWrite(uint16_t us) {
#ifdef ARDUINO
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, servoDuty(us));
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
#else
    (void)us;
#endif
}

static void servoHwStop() {
#ifdef ARDUINO
    ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
#endif
}

// Var servon ska peka för en signal. Hallnodernas vägval ger GREEN (vägen går åt höger på kartan) eller
// YELLOW (åt vänster), se lamp_rule.h. LEFT/RIGHT kommer från testmenyn (l/r).
static uint16_t servoUsFor(LedSignal s) {
    switch (s) {
        case LedSignal::LEFT:
        case LedSignal::YELLOW: return SERVO_LEFT_US;
        case LedSignal::RIGHT:
        case LedSignal::GREEN:  return SERVO_RIGHT_US;
        case LedSignal::CROSS:
        case LedSignal::OFF:
        default:                return SERVO_CENTER_US;
    }
}

static void allOff() {
    digitalWrite(PIN_X, LOW);
    digitalWrite(PIN_LEFT, LOW);
    digitalWrite(PIN_RIGHT, LOW);
}

void LedGuidance::begin() {
    pinMode(PIN_X, OUTPUT);
    pinMode(PIN_LEFT, OUTPUT);
    pinMode(PIN_RIGHT, OUTPUT);
    allOff();
    Serial.println("LED Guidance startad");
}

void LedGuidance::enableServo(bool on) {
    if (on) {
        if (!servoStarted) {
            if (!servoHwStart()) {
                Serial.println("Servon startade inte (LEDC)");
                return;
            }
            servoStarted = true;
            Serial.println("Servo startad pa GPIO18");
        }
        servoOn = true;
        setServoUs(servoUsFor(last));   // efter start: mitten (OFF), annars läget för aktuell signal
    } else {
        if (servoStarted && servoOn) servoHwStop();
        servoOn = false;
        servoPulseUs = 0;
    }
}

void LedGuidance::setServoUs(uint16_t us) {
    servoPulseUs = us;
    servoHwWrite(us);
}

void LedGuidance::setSignal(LedSignal signal) {
    allOff();   // en signal i taget
    last = signal;

    switch (signal) {
        case LedSignal::CROSS:
            digitalWrite(PIN_X, HIGH);
            Serial.println("X-lampan tand");
            break;

        case LedSignal::LEFT:
            digitalWrite(PIN_LEFT, HIGH);
            Serial.println("Vansterpil tand");
            break;

        case LedSignal::RIGHT:
            digitalWrite(PIN_RIGHT, HIGH);
            Serial.println("Hogerpil tand");
            break;

        case LedSignal::GREEN:
            digitalWrite(PIN_LEFT, HIGH);
            Serial.println("Gron lampa tand");
            break;

        case LedSignal::YELLOW:
            digitalWrite(PIN_RIGHT, HIGH);
            Serial.println("Gul lampa tand");
            break;

        case LedSignal::OFF:
        default:
            Serial.println("Alla lampor slackta");
            break;
    }
    if (servoOn) setServoUs(servoUsFor(signal));   // lysdioderna styrs som förut även på servonoderna
}
