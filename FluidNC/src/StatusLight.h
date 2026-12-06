#pragma once

#include "Config.h"
#include "Module.h"
#include "System.h"

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

class StatusLight : public ConfigurableModule {
public:
    enum class LightMode : uint8_t {
        Idle,
        Breathing,
    };

private:
    Pin _output_pin;
    uint32_t _last_pwm_duty = UINT32_MAX;

    uint32_t _pwm_hz = 5000;
    float _idle_percent = 10.0f;
    float _running_percent = 100.0f;
    float _breath_min_percent = 5.0f;
    float _breath_max_percent = 60.0f;
    uint32_t _breath_period_ms = 3000;
    bool _breath_while_moving = true;
    static constexpr uint32_t kLightUpdateMs = 50;

    volatile LightMode _mode = LightMode::Idle;
    volatile bool _homing_sequence_active = false;
    volatile bool _post_homing_motion_started = false;
    TaskHandle_t _task = nullptr;

    static void handleChange(SystemDirty changes, const system_t& state, void* userData);
    void handleChangeDetail(SystemDirty changes, const system_t& state);
    void updateMode(State state);
    static void lightTask(void* parameter);

    void setPercent(float percent);

public:
    StatusLight(const char* name) : ConfigurableModule(name) {}

    StatusLight(const StatusLight&) = delete;
    StatusLight(StatusLight&&) = delete;
    StatusLight& operator=(const StatusLight&) = delete;
    StatusLight& operator=(StatusLight&&) = delete;

    void init() override;

    void validate() override {}
    void afterParse() override {}

    void group(Configuration::HandlerBase& handler) override {
        // @config output_pin
        // @default NO_PIN
        // @pin_attributes pwm
        // GPIO output used for the machine-status light. GPIO13 is a typical choice.
        handler.item("output_pin", _output_pin);

        // @config pwm_hz
        // @default 5000
        // PWM frequency for the status-light output.
        handler.item("pwm_hz", _pwm_hz, 1, 20000000);

        // @config idle_percent
        // @default 10
        // PWM duty while all axes are idle.
        handler.item("idle_percent", _idle_percent, 0.0f, 100.0f);

        // @config running_percent
        // @default 100
        // Legacy setting retained for existing configurations. Running and jogging
        // now use the breathing settings instead.
        handler.item("running_percent", _running_percent, 0.0f, 100.0f);

        // @config breath_min_percent
        // @default 5
        // Minimum PWM duty during the homing breathing effect.
        handler.item("breath_min_percent", _breath_min_percent, 0.0f, 100.0f);

        // @config breath_max_percent
        // @default 60
        // Maximum PWM duty during the homing breathing effect.
        handler.item("breath_max_percent", _breath_max_percent, 0.0f, 100.0f);

        // @config breath_period_ms
        // @default 3000
        // Time for one complete minimum-to-maximum-to-minimum breathing cycle.
        handler.item("breath_period_ms", _breath_period_ms, 100, 60000);

        // @config breath_while_moving
        // @default true
        // When false, only homing uses breathing; regular Cycle/Jog motion stays at idle
        // brightness. Useful for isolating motion jitter caused by PWM light updates.
        handler.item("breath_while_moving", _breath_while_moving);
    }
};
