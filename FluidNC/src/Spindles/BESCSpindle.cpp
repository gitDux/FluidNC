// Copyright (c) 2020 -	Bart Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

/*
    BESCSpindle.cpp

    This a special type of PWM spindle for RC type Brushless DC Speed
    controllers. They use a short pulse for off and a longer pulse for
    full on. The pulse is always a small portion of the full cycle.
    Some BESCs have a special turn on procedure. This may be a one time
    procedure or must be done every time. The user must do that via gcode.

    Important ESC Settings
    50 Hz this is a typical frequency for an ESC
    Some ESCs can handle higher frequencies, but there is no advantage to changing it.

    Determine the typical min and max pulse length of your ESC
    _min_pulse_secs is typically 1ms (0.001 sec) or less
    _max_pulse_secs is typically 2ms (0.002 sec) or more

*/
#include "BESCSpindle.h"
#include "Assertion.h"
#include "NutsBolts.h"
#include "System.h"

namespace Spindles {
    void BESC::validate() {
        PWM::validate();
        Assert(_min_pulse_us < _max_pulse_us, "BESC min_pulse_us must be less than max_pulse_us");
        Assert(_max_pulse_us <= 1000000 / _pwm_freq, "BESC max_pulse_us must fit inside one PWM period");
        if (_idle_keepalive_ms) {
            Assert(_idle_keepalive_pulse_us > _min_pulse_us,
                   "BESC idle_keepalive_pulse_us must be greater than min_pulse_us");
            Assert(_idle_keepalive_pulse_us < _max_pulse_us,
                   "BESC idle_keepalive_pulse_us must be less than max_pulse_us");
        }
    }

    void BESC::init() {
        if (_output_pin.undefined()) {
            log_config_error(name() << " spindle output pin not defined");
            return;  // We cannot continue without the output pin
        }

        is_reversable = _direction_pin.defined();

        // override some settings in the PWM base class to what is required for a BESC
        constrain_with_message(_pwm_freq, besc_pwm_min_freq, besc_pwm_max_freq, "pwm_freq");

        _output_pin.setAttr(Pin::Attr::PWM, _pwm_freq);
        _enable_pin.setAttr(Pin::Attr::Output);

        // BESC PWM typically represents 0 speed as a 1ms pulse and max speed as a 2ms pulse

        // 1000000 is us/sec
        const uint32_t pulse_period_us = 1000000 / _pwm_freq;

        // Calculate the pulse length offset and scaler in counts of the PWM controller
        _min_pulse_counts  = (_min_pulse_us * _output_pin.maxDuty()) / pulse_period_us;
        _pulse_span_counts = ((_max_pulse_us - _min_pulse_us) * _output_pin.maxDuty()) / pulse_period_us;
        if (_idle_keepalive_ms) {
            _idle_keepalive_duty = ((_idle_keepalive_pulse_us - _min_pulse_us) * _output_pin.maxDuty()) /
                                   (_max_pulse_us - _min_pulse_us);
        }

        if (_speeds.size() == 0) {
            _speeds.push_back({ 0, 0.0f });
            _speeds.push_back({ 0, 36.0f });
            _speeds.push_back({ 4000, 45.0f });
            _speeds.push_back({ 20000, 100.0f });
        }

        // Use yaml speed_map to setup speed map for "spindle speed" conversion to timer counts used by PWM controller
        //setupSpeeds(_pulse_span_counts); // Map the counts for just the part of the pulse that changes to keep math inside 32bits later...
        setupSpeeds(_output_pin.maxDuty());  // Map the entire pulse width period in counts

        _minimum_run_duty = 0;
        for (const auto& entry : _speeds) {
            if (entry.offset && (!_minimum_run_duty || entry.offset < _minimum_run_duty)) {
                _minimum_run_duty = entry.offset;
            }
        }

        // Force the first zero-speed write through set_output().  Without the sentinel,
        // the inherited zero initialization suppresses that write and the ESC receives
        // no minimum-throttle pulses, so many RC ESCs never arm.
        _current_pwm_duty = ~uint32_t(0);
        stop();
        init_atc();
        config_message();

        if (_arm_ms) {
            log_info(name() << " ESC arming at minimum throttle for " << _arm_ms << " ms");
            delay_ms(_arm_ms);
            log_info(name() << " ESC armed and ready");
        }

        if (_idle_keepalive_ms) {
            BaseType_t result = xTaskCreate(idleKeepaliveTask, "besc_keepalive", 2048, this, 0, &_idle_keepalive_task);
            if (result != pdPASS) {
                log_error(name() << " ESC idle keepalive task could not be started");
                _idle_keepalive_task = nullptr;
            } else {
                log_info(name() << " ESC idle keepalive every " << _idle_keepalive_ms << " ms at "
                                << _idle_keepalive_pulse_us << " us");
            }
        }
    }

    void BESC::idleKeepaliveTask(void* parameter) {
        auto* self = static_cast<BESC*>(parameter);

        for (;;) {
            vTaskDelay(pdMS_TO_TICKS(self->_idle_keepalive_ms));

            // PwmPin::setDuty can wait for a 50 Hz PWM frame. Do not let an
            // idle ESC pulse interrupt step-segment preparation during motion.
            if (!self->_idle_keepalive_allowed || sys.abort() || inMotionState()) {
                continue;
            }

            self->set_output(self->_idle_keepalive_duty);

            const uint32_t frame_ms = self->_pwm_freq < 1000 ? 1000 / self->_pwm_freq : 1;
            vTaskDelay(pdMS_TO_TICKS(frame_ms));

            // setState() clears this flag before changing speed. Never let the
            // task overwrite a spindle command that arrived during the pulse.
            if (self->_idle_keepalive_allowed && !sys.abort()) {
                self->set_output(0);
            }
        }
    }

    void BESC::setState(SpindleState state, SpindleSpeed speed) {
        _idle_keepalive_allowed = false;

        // An abort must never wait for a programmed deceleration ramp.
        if (sys.abort()) {
            if (state == SpindleState::Disable) {
                set_output(0);
                set_enable(false);
                _current_state = SpindleState::Disable;
                _current_speed = 0;
            }
            return;
        }

        if (_output_pin.undefined()) {
            log_config_error(name() << " spindle output_pin not defined");
            return;
        }

        // M5 uses the ESC's minimum-throttle pulse directly. The speed map
        // only selects running endpoints; it must not shape the stop ramp.
        uint32_t target_duty = state == SpindleState::Disable ? 0 : mapSpeed(state, speed);
        uint32_t start_duty  = _current_pwm_duty == ~uint32_t(0) ? 0 : _current_pwm_duty;

        if (state != SpindleState::Disable) {
            set_direction(state == SpindleState::Cw);
            set_enable(true);
        }

        // Do not spend the visible ramp inside the ESC's non-running dead band.
        // Enter the minimum runnable pulse first, then ramp smoothly from there.
        if (target_duty && start_duty < _minimum_run_duty) {
            start_duty = _minimum_run_duty;
            set_output(start_duty);
        }

        // The ESC responds to pulse width, so scale the ramp by the actual
        // output change. This also keeps speed-map breakpoints from changing
        // the slope and makes spinup_ms/spindown_ms the full-range duration.
        uint32_t delta_duty = target_duty > start_duty ? target_duty - start_duty : start_duty - target_duty;
        uint32_t ramp_ms = 0;
        if (delta_duty && _output_pin.maxDuty()) {
            uint32_t configured_ms = target_duty > start_duty ? _spinup_ms : _spindown_ms;
            ramp_ms = uint32_t((uint64_t(configured_ms) * delta_duty) / _output_pin.maxDuty());
        }

        auto ramp_output = [this](uint32_t from, uint32_t to, uint32_t duration_ms) {
            constexpr uint32_t ramp_step_ms = 20;
            if (!duration_ms) {
                set_output(to);
                return true;
            }
            int64_t delta = int64_t(to) - int64_t(from);
            const uint32_t start_ms = get_ms();
            uint32_t elapsed_ms = 0;
            while (elapsed_ms < duration_ms) {
                uint32_t step_ms = duration_ms - elapsed_ms < ramp_step_ms ? duration_ms - elapsed_ms : ramp_step_ms;
                if (!dwell_ms(step_ms, DwellMode::SysSuspend)) return false;
                // set_output() can itself wait for a PWM frame. Use wall time
                // so that delay does not stretch the configured ramp duration.
                elapsed_ms = get_ms() - start_ms;
                if (elapsed_ms > duration_ms) elapsed_ms = duration_ms;
                set_output(uint32_t(int64_t(from) + delta * elapsed_ms / duration_ms));
            }
            return true;
        };

        bool completed = ramp_output(start_duty, target_duty, ramp_ms);
        if (!completed) {
            set_output(0);
            set_enable(false);
            _current_state = SpindleState::Disable;
            _current_speed = 0;
            return;
        }

        set_output(target_duty);
        if (state == SpindleState::Disable) set_enable(false);
        _current_state = state;
        _current_speed = speed;
        _idle_keepalive_allowed = state == SpindleState::Disable;
    }

    void IRAM_ATTR BESC::set_output(uint32_t duty) {
        if (_output_pin.undefined()) {
            return;
        }

        // to prevent excessive calls to pwmSetDuty, make sure duty has changed
        if (duty == _current_pwm_duty) {
            return;
        }

        _current_pwm_duty = duty;

        // This maps the dev_speed range of 0..(1<<_pwm_precision) into the pulse length
        // where _min_pulse_counts represents off and (_min_pulse_counts + _pulse_span_counts)
        // represents full on.  Typically the off value is a 1ms pulse length and the
        // full on value is a 2ms pulse.
        // uint32_t pulse_counts = _min_pulse_counts + (_pulse_span_counts * (uint64_t) duty)/_pwm->period();
        _output_pin.setDuty(_min_pulse_counts + (_pulse_span_counts * (uint64_t)duty) / _output_pin.maxDuty());
        // _output_pin.setDuty(_min_pulse_counts+duty); // More efficient by keeping math within 32bits??
        // log_info(name() << " duty:" << duty << " _min_pulse_counts:" << _min_pulse_counts
        //                 << " _pulse_span_counts:" << _pulse_span_counts << " pulse_counts" << pulse_counts);
    }

    // prints the startup message of the spindle config
    void BESC::config_message() {
        log_info(name() << " Spindle Out:" << _output_pin.name() << " Min:" << _min_pulse_us << "us Max:" << _max_pulse_us
                        << "us Freq:" << _pwm_freq << "Hz Arm:" << _arm_ms << "ms Full Period count:" << _output_pin.maxDuty()
                        << " Idle keepalive:" << _idle_keepalive_ms << "ms/" << _idle_keepalive_pulse_us << "us" << atc_info());
    }

    // Configuration registration
    namespace {
        SpindleFactory::InstanceBuilder<BESC> registration("BESC");
    }
}
