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
    }

    void BESC::setState(SpindleState state, SpindleSpeed speed) {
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

        uint32_t target_duty = mapSpeed(state, speed);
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

        bool stopping = state == SpindleState::Disable && target_duty == 0 && start_duty > 0;
        uint32_t ramp_target = stopping && start_duty > _minimum_run_duty ? _minimum_run_duty : target_duty;
        uint32_t delta_duty  = ramp_target > start_duty ? ramp_target - start_duty : start_duty - ramp_target;
        uint32_t configured_ramp_ms;
        uint32_t maximum_speed = maxSpeed();
        uint32_t start_speed = _current_state == SpindleState::Disable ? 0 : _current_speed;
        uint32_t target_speed = state == SpindleState::Disable ? 0 : speed;
        if (maximum_speed) {
            if (start_speed > maximum_speed) start_speed = maximum_speed;
            if (target_speed > maximum_speed) target_speed = maximum_speed;
        }
        uint32_t delta_speed = target_speed > start_speed ? target_speed - start_speed : start_speed - target_speed;
        configured_ramp_ms = target_speed > start_speed ? _spinup_ms : _spindown_ms;

        // spinup_ms/spindown_ms describe a full 0..maxSpeed change.  The actual
        // ramp duration follows t = deltaV / acceleration, so it scales directly
        // with the requested G-code speed difference rather than PWM duty.
        uint32_t ramp_ms = 0;
        if (configured_ramp_ms && delta_speed && delta_duty && maximum_speed) {
            ramp_ms = uint32_t((uint64_t(configured_ramp_ms) * delta_speed) / maximum_speed);
        } else {
            ramp_ms = 0;
        }

        constexpr uint32_t ramp_step_ms = 20;
        uint32_t steps = ramp_ms / ramp_step_ms;
        if (ramp_ms && !steps) steps = 1;

        int64_t delta = int64_t(ramp_target) - int64_t(start_duty);
        for (uint32_t step = 1; step <= steps; ++step) {
            uint32_t duty = uint32_t(int64_t(start_duty) + delta * step / steps);
            set_output(duty);
            if (!dwell_ms(ramp_step_ms, DwellMode::SysSuspend)) {
                set_output(0);
                set_enable(false);
                _current_state = SpindleState::Disable;
                _current_speed = 0;
                return;
            }
        }

        set_output(ramp_target);
        if (stopping) set_output(0);
        if (state == SpindleState::Disable) set_enable(false);
        _current_state = state;
        _current_speed = speed;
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
                        << atc_info());
    }

    // Configuration registration
    namespace {
        SpindleFactory::InstanceBuilder<BESC> registration("BESC");
    }
}
