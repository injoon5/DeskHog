#pragma once

#include <Arduino.h>

namespace Bounce2 {

class Button {
public:
    void attach(int pin, int mode = INPUT) {
        _pin = pin;
        _mode = mode;
        (void)_mode;
    }
    void interval(uint16_t ms) { _interval = ms; }
    void setPressedState(int state) { _pressedState = state; }

    // Host injects logical pressed (true = button held)
    void simSetHeld(bool held) { _heldTarget = held; }

    void update() {
        // Edges are one-shot per update() — clear first so pressed() never sticks
        _rose = false;
        _fell = false;
        unsigned long now = millis();
        if (now - _lastChange < _interval) return;
        if (_held != _heldTarget) {
            _lastChange = now;
            _previous = _held;
            _held = _heldTarget;
            _rose = (_held && !_previous);
            _fell = (!_held && _previous);
        }
    }

    bool pressed() { return _rose; }
    bool released() { return _fell; }
    bool isPressed() const { return _held; }
    int read() const {
        // Return raw pin level matching pressed-state convention
        if (_pressedState == HIGH)
            return _held ? HIGH : LOW;
        return _held ? LOW : HIGH;
    }

private:
    int _pin = -1;
    int _mode = INPUT;
    int _pressedState = HIGH;
    uint16_t _interval = 5;
    bool _held = false;
    bool _heldTarget = false;
    bool _previous = false;
    bool _rose = false;
    bool _fell = false;
    unsigned long _lastChange = 0;
};

} // namespace Bounce2
