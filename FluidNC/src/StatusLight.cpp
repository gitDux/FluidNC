// Copyright (c) 2026
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "StatusLight.h"

#include "Logging.h"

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
    if (duty == _last_pwm_duty) {
        return;
    }
    _last_pwm_duty = duty;
    _output_pin.setDuty(duty);
}

void StatusLight::handleChangeDetail(SystemDirty changes, const system_t& state) {
    if ((static_cast<int>(changes) & static_cast<int>(SystemDirty::State)) == 0) {
        return;
    }

    updateMode(state.state());
}

void StatusLight::updateMode(State state) {
    if (state == State::Homing) {
        // One homing light sequence covers every XYZ homing phase, the gaps
        // between axes, and the final A-axis move started by after_homing.
        _homing_sequence_active    = true;
        _post_homing_motion_started = false;
        _mode                       = LightMode::Breathing;
        return;
    }

    if (_homing_sequence_active) {
        if (state == State::Cycle) {
            _post_homing_motion_started = true;
        }

        // Homing itself briefly enters Idle before the after_homing macro starts
        // A-182.  Only the Idle transition after that motion may end the unified
        // homing light sequence.
        if (state == State::Idle && _post_homing_motion_started) {
            _homing_sequence_active     = false;
            _post_homing_motion_started = false;
            _mode                       = LightMode::Idle;
            return;
        }

        if (state == State::Alarm || state == State::ConfigAlarm || state == State::Critical) {
            _homing_sequence_active     = false;
            _post_homing_motion_started = false;
            _mode                       = LightMode::Idle;
            return;
        }

        _mode = LightMode::Breathing;
        return;
    }

    switch (state) {
        case State::Cycle:
        case State::Jog:
            _mode = _breath_while_moving ? LightMode::Breathing : LightMode::Idle;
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
        // Poll as well as listening for state changes so short scheduler delays
        // cannot split one homing sequence into several visible animations.
        self->updateMode(sys.state());

        LightMode mode = self->_mode;

        if (mode == LightMode::Idle) {
            self->setPercent(self->_idle_percent);
        } else {
            const uint32_t elapsed = millis() % self->_breath_period_ms;
            const float phase = static_cast<float>(elapsed) / static_cast<float>(self->_breath_period_ms);
            const float breathing = phase < 0.5f ? (phase * 2.0f) : ((1.0f - phase) * 2.0f);
            const float percent = self->_breath_min_percent
                + (self->_breath_max_percent - self->_breath_min_percent) * breathing;
            self->setPercent(percent);
        }

        vTaskDelay(pdMS_TO_TICKS(kLightUpdateMs));
    }
}

void StatusLight::init() {
    if (_output_pin.undefined()) {
        log_info("Status light disabled (output_pin: NO_PIN)");
        return;
    }

    _output_pin.setAttr(Pin::Attr::PWM, _pwm_hz);
    _output_pin.setDuty(0);
    _last_pwm_duty = 0;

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
        0,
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
