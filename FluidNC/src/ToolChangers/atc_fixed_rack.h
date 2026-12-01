// Copyright (c) 2026
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#pragma once

#include "atc.h"
#include "Machine/Macros.h"

#include <vector>

namespace ATCs {
    class FixedRackATC : public ATC {
    public:
        FixedRackATC(const char* name) : ATC(name) {}

        FixedRackATC(const FixedRackATC&)            = delete;
        FixedRackATC(FixedRackATC&&)                 = delete;
        FixedRackATC& operator=(const FixedRackATC&) = delete;
        FixedRackATC& operator=(FixedRackATC&&)      = delete;

        void init() override;
        void probe_notification() override {}
        bool tool_change(tool_t new_tool, bool pre_select, bool set_tool, Channel* channel) override;
        bool control(uint8_t action) override;
        void stop() override;

        void validate() override;
        void group(Configuration::HandlerBase& handler) override;

    private:
        static constexpr size_t ToolCount = 5;

        struct ToolPosition {
            std::vector<float> fixed;
            std::vector<float> insert;
        };

        ToolPosition _tools[ToolCount];

        float _safe_z            = 0.0f;
        float _z_feed            = 100.0f;
        float _rack_feed         = 100.0f;
        float _release_seconds   = 1.0f;
        float _clamp_seconds     = 1.0f;

        Pin _pushrod_release_pin;
        Pin _pushrod_clamp_pin;

        Macro _macro;

        void move_to_safe_z();
        void move_above(const std::vector<float>& position);
        void move_z_to(const std::vector<float>& position);
        void move_rack_to(const std::vector<float>& position);
        void release_tool();
        void clamp_tool();
        void put_tool(tool_t tool);
        void take_tool(tool_t tool, bool clamp_is_open);
    };
}
