// Copyright (c) 2026
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "atc_fixed_rack.h"

#include "GCode.h"
#include "Machine/Homing.h"
#include "Machine/MachineConfig.h"
#include "Protocol.h"

namespace ATCs {
    void FixedRackATC::init() {
        _pushrod_release_pin.setAttr(Pin::Attr::Output);
        _pushrod_clamp_pin.setAttr(Pin::Attr::Output);
        stop();

        log_info("ATC:" << name() << " release:" << _pushrod_release_pin.name() << " clamp:" << _pushrod_clamp_pin.name());
    }

    void FixedRackATC::validate() {
        Assert(_pushrod_release_pin.defined(), "ATC pushrod_release_pin must be configured");
        Assert(_pushrod_clamp_pin.defined(), "ATC pushrod_clamp_pin must be configured");

        for (size_t index = 0; index < ToolCount; ++index) {
            Assert(_tools[index].fixed.size() == 3, "ATC tool%u_fixed_mpos_mm must contain X Y Z", unsigned(index + 1));
            Assert(_tools[index].insert.size() == 3, "ATC tool%u_insert_mpos_mm must contain X Y Z", unsigned(index + 1));
        }
    }

    void FixedRackATC::stop() {
        if (_pushrod_release_pin.defined()) {
            _pushrod_release_pin.synchronousWrite(false);
        }
        if (_pushrod_clamp_pin.defined()) {
            _pushrod_clamp_pin.synchronousWrite(false);
        }
    }

    bool FixedRackATC::control(uint8_t action) {
        switch (action) {
            case 0:
                stop();
                return true;

            case 1:
                _pushrod_clamp_pin.synchronousWrite(false);
                _pushrod_release_pin.synchronousWrite(true);
                return true;

            case 2:
                _pushrod_release_pin.synchronousWrite(false);
                _pushrod_clamp_pin.synchronousWrite(true);
                return true;

            default:
                stop();
                return false;
        }
    }

    void FixedRackATC::move_to_safe_z() {
        _macro.addf("G53G0Z%s", formatFloat(_safe_z, 3).c_str());
    }

    void FixedRackATC::move_above(const std::vector<float>& position) {
        move_to_safe_z();
        _macro.addf("G53G0X%sY%s", formatFloat(position[0], 3).c_str(), formatFloat(position[1], 3).c_str());
    }

    void FixedRackATC::move_z_to(const std::vector<float>& position) {
        _macro.addf("G53G1Z%sF%s", formatFloat(position[2], 3).c_str(), formatFloat(_z_feed, 3).c_str());
    }

    void FixedRackATC::move_rack_to(const std::vector<float>& position) {
        _macro.addf("G53G1X%sY%sZ%sF%s",
                    formatFloat(position[0], 3).c_str(),
                    formatFloat(position[1], 3).c_str(),
                    formatFloat(position[2], 3).c_str(),
                    formatFloat(_rack_feed, 3).c_str());
    }

    void FixedRackATC::release_tool() {
        _macro.addf("M100P1Q%s", formatFloat(_release_seconds, 3).c_str());
    }

    void FixedRackATC::clamp_tool() {
        _macro.addf("M100P2Q%s", formatFloat(_clamp_seconds, 3).c_str());
    }

    void FixedRackATC::put_tool(tool_t tool) {
        const auto& position = _tools[tool - 1];

        move_above(position.insert);
        move_z_to(position.insert);
        release_tool();
        move_rack_to(position.fixed);
        move_to_safe_z();
    }

    void FixedRackATC::take_tool(tool_t tool, bool clamp_is_open) {
        const auto& position = _tools[tool - 1];

        if (!clamp_is_open) {
            release_tool();
        }
        move_above(position.fixed);
        move_z_to(position.fixed);
        move_rack_to(position.insert);
        clamp_tool();
        move_to_safe_z();
    }

    bool FixedRackATC::tool_change(tool_t new_tool, bool pre_select, bool set_tool, Channel* channel) {
        if (pre_select) {
            return false;
        }

        // M61 only informs the controller which tool is currently installed.
        if (set_tool) {
            return false;
        }

        if (new_tool > ToolCount) {
            log_error("ATC tool number must be between 0 and " << ToolCount);
            send_alarm(ExecAlarm::SpindleControl);
            return false;
        }

        const int32_t old_tool = gc_state.current_tool;
        if (old_tool < 0 || old_tool > int32_t(ToolCount)) {
            log_error("ATC current tool is unknown; use M61 Q0..5 before M6");
            send_alarm(ExecAlarm::SpindleControl);
            return false;
        }

        if (!Machine::Homing::axis_is_homed(X_AXIS) || !Machine::Homing::axis_is_homed(Y_AXIS) ||
            !Machine::Homing::axis_is_homed(Z_AXIS)) {
            log_error("ATC requires homed X, Y and Z axes");
            send_alarm(ExecAlarm::Unhomed);
            return false;
        }

        protocol_buffer_synchronize();
        _macro.erase();

        // Preserve the caller's modal state.  M73 is automatically restored
        // when this macro job finishes.
        _macro.addf("M73");
        _macro.addf("M5");
        _macro.addf("G21");
        _macro.addf("G90");

        bool clamp_is_open = false;
        if (old_tool > 0) {
            put_tool(tool_t(old_tool));
            clamp_is_open = true;
        }

        // T0 means leave the spindle empty after returning the old tool.
        if (new_tool > 0) {
            take_tool(new_tool, clamp_is_open);
        }

        move_to_safe_z();
        _macro.addf("M61Q%u", unsigned(new_tool));

        return _macro.run(channel, true);
    }

    void FixedRackATC::group(Configuration::HandlerBase& handler) {
        // @config safe_z_mpos_mm
        // @default 0.0
        // Machine-coordinate Z clearance used for every rapid XY move.
        handler.item("safe_z_mpos_mm", _safe_z, -100000.0f, 100000.0f);

        // @config z_feed_mm_per_min
        // @default 100.0
        // Controlled Z feed while entering or leaving a tool position.
        handler.item("z_feed_mm_per_min", _z_feed, 1.0f, 100000.0f);

        // @config rack_feed_mm_per_min
        // @default 100.0
        // Controlled feed between a tool's insert and fixed positions.
        handler.item("rack_feed_mm_per_min", _rack_feed, 1.0f, 100000.0f);

        // @config pushrod_release_pin
        // @default NO_PIN
        // Pushrod motor direction that releases the spindle tool clamp.
        handler.item("pushrod_release_pin", _pushrod_release_pin);

        // @config pushrod_clamp_pin
        // @default NO_PIN
        // Pushrod motor direction that clamps the spindle tool clamp.
        handler.item("pushrod_clamp_pin", _pushrod_clamp_pin);

        // @config release_seconds
        // @default 1.0
        // Time to drive the pushrod in the tool-release direction.
        handler.item("release_seconds", _release_seconds, 0.001f, 60.0f);

        // @config clamp_seconds
        // @default 1.0
        // Time to drive the pushrod in the tool-clamp direction.
        handler.item("clamp_seconds", _clamp_seconds, 0.001f, 60.0f);

        // @config tool1_fixed_mpos_mm
        // Tool 1 fully retained in its rack slot, as machine-coordinate X Y Z.
        handler.item("tool1_fixed_mpos_mm", _tools[0].fixed);
        // @config tool1_insert_mpos_mm
        // Tool 1 clear of the rack catch, as machine-coordinate X Y Z.
        handler.item("tool1_insert_mpos_mm", _tools[0].insert);

        // @config tool2_fixed_mpos_mm
        // Tool 2 fully retained in its rack slot, as machine-coordinate X Y Z.
        handler.item("tool2_fixed_mpos_mm", _tools[1].fixed);
        // @config tool2_insert_mpos_mm
        // Tool 2 clear of the rack catch, as machine-coordinate X Y Z.
        handler.item("tool2_insert_mpos_mm", _tools[1].insert);

        // @config tool3_fixed_mpos_mm
        // Tool 3 fully retained in its rack slot, as machine-coordinate X Y Z.
        handler.item("tool3_fixed_mpos_mm", _tools[2].fixed);
        // @config tool3_insert_mpos_mm
        // Tool 3 clear of the rack catch, as machine-coordinate X Y Z.
        handler.item("tool3_insert_mpos_mm", _tools[2].insert);

        // @config tool4_fixed_mpos_mm
        // Tool 4 fully retained in its rack slot, as machine-coordinate X Y Z.
        handler.item("tool4_fixed_mpos_mm", _tools[3].fixed);
        // @config tool4_insert_mpos_mm
        // Tool 4 clear of the rack catch, as machine-coordinate X Y Z.
        handler.item("tool4_insert_mpos_mm", _tools[3].insert);

        // @config tool5_fixed_mpos_mm
        // Tool 5 fully retained in its rack slot, as machine-coordinate X Y Z.
        handler.item("tool5_fixed_mpos_mm", _tools[4].fixed);
        // @config tool5_insert_mpos_mm
        // Tool 5 clear of the rack catch, as machine-coordinate X Y Z.
        handler.item("tool5_insert_mpos_mm", _tools[4].insert);
    }

    namespace {
        ATCFactory::InstanceBuilder<FixedRackATC> registration("atc_fixed_rack");
    }
}
