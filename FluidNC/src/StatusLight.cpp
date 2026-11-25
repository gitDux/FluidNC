// Copyright (c) 2026
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "StatusLight.h"

#include "Logging.h"

#include <cmath>

namespace {
    constexpr float kPi = 3.14159265358979323846f;
}

void StatusLight::setPercent(float percent) {
    if (_output_pin.undefined()) {
        return;
    }

    if (percent < 0.0f) {
        percent = 0.0f;
    }
    if (percent > 100.0f) {
        percent = 100.0f;
    }

    const uint32_t period = _output_pin.maxDuty();
    const uint32_t duty = static_cast<uint32_t>((percent * period / 100.0f) + 0.5f);
    _output_pin.setDuty(duty);
}

void StatusLight::handleChangeDetail(SystemDirty changes, const system_t& state) {
    if ((static_cast<int>(changes) & static_cast<int>(SystemDirty::State)) == 0) {
        return;
    }

    switch (state.state()) {
        case State::Homing:
        case State::Cycle:
        case State::Jog:
            _mode = LightMode::Breathing;
            break;
        case State::Idle:
        default:
            _mode = LightMode::Idle;
            break;
    }
}

void StatusLight::handleChange(SystemDirty changes, const system_t& state, void* userData) {
    static_cast<StatusLight*>(userData)->handleChangeDetail(changes, state);
}

void StatusLight::lightTask(void* parameter) {
    auto* self = static_cast<StatusLight*>(parameter);

    for (;;) {
        // Re-check motion directly every 20 ms. A homing cycle may briefly change
        // through Idle between phases, so keep the breathing state latched for
        // 500 ms after motion stops. This prevents visible duty-level jumps.
        const uint32_t now = millis();
        if (inMotionState()) {
            self->_mode = LightMode::Breathing;
            self->_breath_hold_until_ms = now + 500;
        } else if (static_cast<int32_t>(now - self->_breath_hold_until_ms) < 0) {
            self->_mode = LightMode::Breathing;
        } else {
            self->_mode = LightMode::Idle;
        }

        LightMode mode = self->_mode;

        if (mode == LightMode::Idle) {
            self->setPercent(self->_idle_percent);
        } else {
            const uint32_t elapsed = millis() % self->_breath_period_ms;
            const float phase = (2.0f * kPi * elapsed) / static_cast<float>(self->_breath_period_ms);
            const float breathing = (1.0f - std::cos(phase)) * 0.5f;
            const float percent = self->_breath_min_percent
                + (self->_breath_max_percent - self->_breath_min_percent) * breathing;
            self->setPercent(percent);
        }

        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

void StatusLight::init() {
    if (_output_pin.undefined()) {
        log_info("Status light disabled (output_pin: NO_PIN)");
        return;
    }

    _output_pin.setAttr(Pin::Attr::PWM, _pwm_hz);
    _output_pin.setDuty(0);

    sys.register_change_handler(handleChange, this);

    if (inMotionState()) {
        _mode = LightMode::Breathing;
    } else {
        _mode = LightMode::Idle;
    }

    BaseType_t result = xTaskCreate(
        lightTask,
        "status_light",
        2048,
        this,
        1,
        &_task);

    if (result != pdPASS) {
        log_error("Status light task could not be started");
        _task = nullptr;
    } else {
        log_info("Status light " << _output_pin.name()
                 << " PWM:" << _pwm_hz << "Hz"
                 << " idle:" << _idle_percent << "%"
                 << " breath:" << _breath_min_percent << "-" << _breath_max_percent << "%");
    }
}

namespace {
    ConfigurableModuleFactory::InstanceBuilder<StatusLight> registration("status_light");
}
