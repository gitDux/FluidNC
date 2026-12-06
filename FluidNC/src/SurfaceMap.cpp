#include "SurfaceMap.h"

#include "Settings.h"
#include "InputFile.h"
#include "FileStream.h"
#include "GCode.h"
#include "Job.h"
#include "MotionControl.h"
#include "Protocol.h"
#include "System.h"
#include "Driver/watchdog.h"
#include "Machine/MachineConfig.h"
#include "Machine/Homing.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <vector>

// Pads CSV: one conductive pad center (work X,Y in mm) per line.
// The G-code's work Z=0 is the datum at work X=0,Y=0. Each face is probed
// separately and gets its own map file. G0, jogging and probing are never
// height-compensated; only the selected Surface/Run job's G1/G2/G3 are.
namespace {
    constexpr size_t max_samples = 1024;
    struct Point {
        float x, y, z;
    };
    struct Bounds {
        float xmin = std::numeric_limits<float>::infinity();
        float ymin = std::numeric_limits<float>::infinity();
        float xmax = -std::numeric_limits<float>::infinity();
        float ymax = -std::numeric_limits<float>::infinity();
        void add(float x, float y) {
            xmin = std::min(xmin, x); ymin = std::min(ymin, y);
            xmax = std::max(xmax, x); ymax = std::max(ymax, y);
        }
        bool valid() const { return std::isfinite(xmin); }
    };

    std::vector<Point> samples;
    Bounds sample_bounds;
    float reference_height = 0;
    float segment_mm = 1;
    Channel* surface_job = nullptr;
    std::atomic<bool> enabled { false };

    void origin(float values[3]) {
        for (int axis = 0; axis < 3; ++axis) {
            values[axis] = gc_state.coord_system[axis] + gc_state.coord_offset[axis] + gc_state.tool_length_offset[axis];
        }
    }

    bool xyz_homed() {
        return Machine::Homing::axis_is_homed(X_AXIS) && Machine::Homing::axis_is_homed(Y_AXIS) &&
               Machine::Homing::axis_is_homed(Z_AXIS);
    }

    bool number(const char*& p, float& value) {
        while (*p == ' ' || *p == '\t') ++p;
        char* end;
        value = strtof(p, &end);
        if (end == p || !std::isfinite(value)) return false;
        p = end;
        return true;
    }

    bool xy_line(const char* line, float& x, float& y) {
        const char* p = line;
        if (!number(p, x)) return false;
        while (*p == ' ' || *p == '\t') ++p;
        if (*p++ != ',') return false;
        if (!number(p, y)) return false;
        while (*p == ' ' || *p == '\t' || *p == '\r') ++p;
        return !*p;
    }

    bool xyz_line(const char* line, Point& point) {
        const char* p = line;
        if (!number(p, point.x)) return false;
        while (*p == ' ' || *p == '\t') ++p;
        if (*p++ != ',') return false;
        if (!number(p, point.y)) return false;
        while (*p == ' ' || *p == '\t') ++p;
        if (*p++ != ',') return false;
        if (!number(p, point.z)) return false;
        while (*p == ' ' || *p == '\t' || *p == '\r') ++p;
        return !*p;
    }

    // Conservative parser: reject constructs whose XY extent cannot be
    // determined without executing the program.
    Error machining_bounds(InputFile& file, Bounds& bounds) {
        bool absolute = gc_state.modal.distance == Distance::Absolute;
        bool metric = gc_state.modal.units == Units::Mm;
        bool xy_plane = gc_state.modal.plane_select == Plane::XY;
        bool have_x = false, have_y = false;
        float x = 0, y = 0;
        int motion = -1;
        char line[256];
        Error err;
        while ((err = file.readLine(line, 255)) == Error::Ok) {
            feed_watchdog();
            int comment = 0;
            for (char* p = line; *p; ++p) {
                if (*p == ';') { *p = 0; break; }
                if (*p == '(') { ++comment; *p = ' '; continue; }
                if (*p == ')') { if (!comment) return Error::InvalidValue; --comment; *p = ' '; continue; }
                if (comment) *p = ' ';
            }
            if (comment) return Error::InvalidValue;
            bool has_x = false, has_y = false, has_i = false, has_j = false, has_r = false, has_p = false;
            bool machine_coords = false;
            float nx = 0, ny = 0, i = 0, j = 0, rotations = 0;
            for (const char* p = line; *p;) {
                if (*p == ' ' || *p == '\t' || *p == '%') { ++p; continue; }
                char word = *p++;
                if (word >= 'a' && word <= 'z') word -= 'a' - 'A';
                if (word < 'A' || word > 'Z') return Error::InvalidValue;
                float value;
                if (!number(p, value)) return Error::InvalidValue;
                switch (word) {
                    case 'G': {
                        int code = int(value);
                        if (fabsf(value - 91.1f) < 0.0001f) break;
                        if (float(code) != value) return Error::GcodeUnsupportedCommand;
                        if (code >= 0 && code <= 3) motion = code;
                        else if (code == 53) machine_coords = true;
                        else if (code == 90) absolute = true;
                        else if (code == 21) metric = true;
                        else if (code == 17) xy_plane = true;
                        else if (code >= 54 && code <= 59 && code - 54 == int(gc_state.modal.coord_select)) {}
                        else if (code == 94 || code == 40 || code == 4) {}
                        else return Error::GcodeUnsupportedCommand;
                        break;
                    }
                    case 'X': nx = value; has_x = true; break;
                    case 'Y': ny = value; has_y = true; break;
                    case 'I': i = value; has_i = true; break;
                    case 'J': j = value; has_j = true; break;
                    case 'R': has_r = true; break;
                    case 'P': rotations = value; has_p = true; break;
                    case 'M': {
                        int code = int(value);
                        if (float(code) != value || code == 6 || code == 61 ||
                            !((code >= 0 && code <= 5) || (code >= 7 && code <= 9) ||
                              code == 30 || (code >= 62 && code <= 73))) return Error::GcodeUnsupportedCommand;
                        break;
                    }
                    case 'Z': case 'F': case 'S': case 'N': case 'T': break;
                    default: return Error::GcodeUnsupportedCommand;
                }
            }
            // G53 Z-only retracts do not change the work XY position or bounds.
            // Reject G53 XY moves until they can be converted to work coordinates.
            if (machine_coords) {
                if (has_x || has_y || has_i || has_j || has_r || motion > 1) return Error::GcodeUnsupportedCommand;
                continue;
            }
            if (!(has_x || has_y || has_i || has_j || has_r)) continue;
            if (!absolute || !metric || !xy_plane || motion < 0) return Error::GcodeUnsupportedCommand;
            if (motion != 0 && (!have_x || !have_y)) return Error::GcodeInvalidTarget;
            if (motion >= 2 && (has_r || !has_i || !has_j)) return Error::GcodeUnsupportedCommand;
            float ex = has_x ? nx : x, ey = has_y ? ny : y;
            if (motion != 0) {
                bounds.add(x, y);
                bounds.add(ex, ey);
                if (motion >= 2) {
                    float cx = x + i, cy = y + j;
                    float radius = hypotf(i, j);
                    if (!(radius > 0) || fabsf(hypotf(ex - cx, ey - cy) - radius) > 0.05f) return Error::GcodeArcRadiusError;
                    float start = atan2f(y - cy, x - cx);
                    float finish = atan2f(ey - cy, ex - cx);
                    constexpr float tau = 6.28318530718f;
                    float sweep = motion == 3 ? fmodf(finish - start + tau, tau) : fmodf(start - finish + tau, tau);
                    if (sweep < 0.000001f) sweep = tau;
                    if (has_p && rotations > 1) sweep = tau;
                    for (int q = 0; q < 4; ++q) {
                        float angle = q * (tau / 4);
                        float delta = motion == 3 ? fmodf(angle - start + tau, tau) : fmodf(start - angle + tau, tau);
                        if (delta <= sweep) bounds.add(cx + radius * cosf(angle), cy + radius * sinf(angle));
                    }
                }
            }
            x = ex; y = ey;
            have_x |= has_x; have_y |= has_y;
        }
        return err == Error::Eof && bounds.valid() ? Error::Ok : (err == Error::Eof ? Error::GcodeInvalidTarget : err);
    }

    bool interpolate(const std::vector<Point>& points, float x, float y, float& z) {
        if (points.empty()) return false;
        // All points contribute, so the interpolated surface stays continuous
        // when the nearest pad changes. Squared inverse distance keeps the
        // influence of distant pads small.
        float sum = 0, weighted = 0;
        for (const auto& point : points) {
            float d = (point.x - x) * (point.x - x) + (point.y - y) * (point.y - y);
            if (d < 0.000001f) { z = point.z; return true; }
            float weight = 1.0f / (d * d);
            sum += weight;
            weighted += weight * point.z;
        }
        z = weighted / sum;
        return std::isfinite(z);
    }

    bool parse_arguments(const char* parameter, size_t required, std::vector<std::string>& parts) {
        if (!parameter) return false;
        std::string input(parameter);
        size_t start = 0;
        while (true) {
            size_t comma = input.find(',', start);
            parts.push_back(input.substr(start, comma == std::string::npos ? comma : comma - start));
            if (comma == std::string::npos) break;
            start = comma + 1;
        }
        if (parts.size() != required) return false;
        for (auto& part : parts) if (part.empty()) return false;
        return true;
    }

    bool parse_float(const std::string& value, float& result) {
        const char* p = value.c_str();
        if (!number(p, result)) return false;
        while (*p == ' ' || *p == '\t') ++p;
        return !*p;
    }

    Error execute_motion(Channel& out, const char* format, float a, float b = 0, float c = 0) {
        char command[96];
        snprintf(command, sizeof(command), format, double(a), double(b), double(c));
        Error err = gc_execute_line(command, out);
        if (err != Error::Ok) return err;
        return sys.abort() || state_is(State::Alarm) || state_is(State::Critical) ? Error::Reset : Error::Ok;
    }

    Error probe_surface(const char* parameter, AuthenticationLevel, Channel& out) {
        if (!state_is(State::Idle) || Job::active() || enabled.load()) return Error::IdleError;
        if (!xyz_homed()) { log_error_to(out, "Home X/Y/Z before surface probing"); return Error::InvalidValue; }
        if (!config->_probe->exists()) return Error::GcodeUnsupportedCommand;
        if (gc_state.modal.spindle != SpindleState::Disable) return Error::IdleError;
        std::vector<std::string> args;
        if (!parse_arguments(parameter, 7, args)) return Error::InvalidValue;
        float margin, safe_z, probe_z, feed;
        if (!parse_float(args[2], margin) || !parse_float(args[3], safe_z) ||
            !parse_float(args[4], probe_z) || !parse_float(args[5], feed) ||
            margin < 0 || margin > 25 || safe_z <= probe_z || feed <= 0) return Error::InvalidValue;
        float work_origin[3]; origin(work_origin);
        try {
            FluidPath job_path(args[0], LocalFS);
            FluidPath pad_path(args[1], LocalFS);
            FluidPath map_path(args[6], LocalFS);
            if (map_path == job_path || map_path == pad_path) return Error::InvalidValue;
        } catch (const std::filesystem::filesystem_error&) { return Error::FsFailedOpenFile; }
        if (safe_z < gc_state.position[Z_AXIS] - work_origin[Z_AXIS]) {
            log_error_to(out, "Safe Z must be above the current tool position");
            return Error::InvalidValue;
        }
        Bounds bounds;
        std::string job_path;
        try {
            InputFile job(LocalFS, args[0].c_str());
            job_path = job.fpath().string();
            Error err = machining_bounds(job, bounds);
            if (err != Error::Ok) { log_error_to(out, "Cannot determine machining bounds from G-code"); return err; }
        } catch (const ErrorException& ex) { return ex.error(); }
          catch (const std::filesystem::filesystem_error&) { return Error::FsFailedOpenFile; }

        std::vector<Point> pads;
        Bounds pad_bounds;
        try {
            InputFile pad_file(LocalFS, args[1].c_str());
            char line[256];
            Error err;
            while ((err = pad_file.readLine(line, 255)) == Error::Ok) {
                feed_watchdog();
                const char* p = line;
                while (*p == ' ' || *p == '\t') ++p;
                if (!*p || *p == '#') continue;
                if (pads.empty() && (!strcmp(p, "X,Y") || !strcmp(p, "x,y"))) continue;
                float x, y;
                if (!xy_line(p, x, y)) return Error::InvalidValue;
                if (x < bounds.xmin - margin || x > bounds.xmax + margin ||
                    y < bounds.ymin - margin || y > bounds.ymax + margin) continue;
                if (pads.size() == max_samples) return Error::Overflow;
                pads.push_back({ x, y, 0 });
                pad_bounds.add(x, y);
            }
            if (err != Error::Eof) return err;
        } catch (const ErrorException& ex) { return ex.error(); }
          catch (const std::filesystem::filesystem_error&) { return Error::FsFailedOpenFile; }
        if (pads.size() < 3 || pad_bounds.xmin > bounds.xmin || pad_bounds.xmax < bounds.xmax ||
            pad_bounds.ymin > bounds.ymin || pad_bounds.ymax < bounds.ymax) {
            log_error_to(out, "Conductive pads do not surround the machining area");
            return Error::InvalidValue;
        }
        bool two_dimensional = false;
        for (size_t base = 1; base < pads.size() && !two_dimensional; ++base) {
            for (size_t i = base + 1; i < pads.size(); ++i) {
                float area = (pads[base].x - pads[0].x) * (pads[i].y - pads[0].y) -
                             (pads[base].y - pads[0].y) * (pads[i].x - pads[0].x);
                if (fabsf(area) > 0.0001f) { two_dimensional = true; break; }
            }
        }
        if (!two_dimensional) return Error::InvalidValue;
        log_info_to(out, "Surface probe points: " << pads.size());
        gc_modal_t saved_modal = gc_state.modal;
        float saved_feed = gc_state.feed_rate;
        Error result = Error::Ok;
        for (auto& pad : pads) {
            result = execute_motion(out, "G90 G21 G94 G0 Z%.4f", safe_z);
            if (result != Error::Ok) break;
            result = execute_motion(out, "G0 X%.4f Y%.4f", pad.x, pad.y);
            if (result != Error::Ok) break;
            result = execute_motion(out, "G38.2 Z%.4f F%.3f", probe_z, feed);
            if (result != Error::Ok || !probe_succeeded) { if (result == Error::Ok) result = Error::Reset; break; }
            float contact[MAX_N_AXIS];
            steps_to_mpos(contact, probe_steps);
            pad.x = contact[X_AXIS]; pad.y = contact[Y_AXIS]; pad.z = contact[Z_AXIS];
            result = execute_motion(out, "G0 Z%.4f", safe_z);
            if (result != Error::Ok) break;
        }
        protocol_buffer_synchronize();
        gc_state.modal = saved_modal;
        gc_state.feed_rate = saved_feed;
        if (result != Error::Ok) return result;

        try {
            FileStream map(args[6], "w", LocalFS);
            auto write_line = [&map](const char* text) {
                size_t len = strlen(text);
                return map.write(reinterpret_cast<const uint8_t*>(text), len) == len;
            };
            char line[160];
            if (!write_line("SURFACE_MAP_V1\n") || !write_line((job_path + "\n").c_str())) return Error::FsFailedCreateFile;
            snprintf(line, sizeof(line), "%.7f,%.7f,%.7f\n", double(work_origin[0]), double(work_origin[1]), double(work_origin[2]));
            if (!write_line(line)) return Error::FsFailedCreateFile;
            for (const auto& pad : pads) {
                snprintf(line, sizeof(line), "%.7f,%.7f,%.7f\n", double(pad.x), double(pad.y), double(pad.z));
                if (!write_line(line)) return Error::FsFailedCreateFile;
            }
            if (!write_line("END\n")) return Error::FsFailedCreateFile;
            if (!map.close()) return Error::FsFailedCreateFile;
        } catch (const ErrorException& ex) { return ex.error(); }
          catch (const std::filesystem::filesystem_error&) { return Error::FsFailedCreateFile; }
        log_info_to(out, "Surface map saved: " << args[6].c_str());
        return Error::Ok;
    }

    Error run_surface(const char* parameter, AuthenticationLevel, Channel& out) {
        if (!state_is(State::Idle) || Job::active() || enabled.load()) return Error::IdleError;
        if (!xyz_homed()) { log_error_to(out, "Home X/Y/Z before surface machining"); return Error::InvalidValue; }
        std::vector<std::string> args;
        if (!parse_arguments(parameter, 3, args)) return Error::InvalidValue;
        float requested_segment;
        if (!parse_float(args[2], requested_segment) || requested_segment < 0.1f || requested_segment > 5.0f) return Error::InvalidValue;
        std::vector<Point> loaded;
        Bounds loaded_bounds;
        float saved_origin[3], current_origin[3]; origin(current_origin);
        std::string job_path;
        try {
            InputFile job(LocalFS, args[0].c_str());
            job_path = job.fpath().string();
            Bounds job_bounds;
            Error job_err = machining_bounds(job, job_bounds);
            if (job_err != Error::Ok) return job_err;
            InputFile map(LocalFS, args[1].c_str());
            char line[256];
            if (map.readLine(line, 255) != Error::Ok || strcmp(line, "SURFACE_MAP_V1")) return Error::InvalidValue;
            if (map.readLine(line, 255) != Error::Ok || job_path != line) return Error::InvalidValue;
            Point offsets;
            if (map.readLine(line, 255) != Error::Ok || !xyz_line(line, offsets)) return Error::InvalidValue;
            saved_origin[0] = offsets.x; saved_origin[1] = offsets.y; saved_origin[2] = offsets.z;
            for (int axis = 0; axis < 3; ++axis) {
                if (fabsf(current_origin[axis] - saved_origin[axis]) > 0.01f) {
                    log_error_to(out, "Work offset changed since probing"); return Error::InvalidValue;
                }
            }
            Error err;
            bool complete = false;
            while ((err = map.readLine(line, 255)) == Error::Ok) {
                if (!strcmp(line, "END")) { complete = true; break; }
                Point point;
                if (!xyz_line(line, point) || loaded.size() == max_samples) return Error::InvalidValue;
                loaded.push_back(point);
                loaded_bounds.add(point.x, point.y);
            }
            if (!complete || loaded.size() < 3 || map.readLine(line, 255) != Error::Eof) return Error::InvalidValue;
            if (loaded_bounds.xmin > job_bounds.xmin + current_origin[0] ||
                loaded_bounds.xmax < job_bounds.xmax + current_origin[0] ||
                loaded_bounds.ymin > job_bounds.ymin + current_origin[1] ||
                loaded_bounds.ymax < job_bounds.ymax + current_origin[1]) return Error::InvalidValue;
        } catch (const ErrorException& ex) { return ex.error(); }
          catch (const std::filesystem::filesystem_error&) { return Error::FsFailedOpenFile; }
        float reference;
        if (!interpolate(loaded, current_origin[0], current_origin[1], reference)) return Error::InvalidValue;
        InputFile* file;
        Job::save();
        try {
            file = new InputFile(LocalFS, args[0].c_str());
        } catch (const ErrorException& ex) { Job::restore(); return ex.error(); }
          catch (const std::filesystem::filesystem_error&) { Job::restore(); return Error::FsFailedOpenFile; }
        samples.swap(loaded);
        sample_bounds = loaded_bounds;
        reference_height = reference;
        segment_mm = requested_segment;
        surface_job = file;
        enabled.store(true);
        Job::nest(file, &out, Job::dispatch_channel);
        return Error::Deferred;
    }
}

bool surface_map_active() { return enabled.load(); }

bool surface_map_applies_to_current_line() {
    return enabled.load() && Job::dispatch_channel == surface_job;
}

float surface_map_segment_length() { return segment_mm; }

bool surface_map_offset(float x, float y, float& offset) {
    if (!enabled.load() || x < sample_bounds.xmin - 0.01f || x > sample_bounds.xmax + 0.01f ||
        y < sample_bounds.ymin - 0.01f || y > sample_bounds.ymax + 0.01f) return false;
    float z;
    if (!interpolate(samples, x, y, z)) return false;
    offset = z - reference_height;
    return true;
}

void surface_map_job_ended(Channel* channel) {
    if (channel == surface_job) {
        enabled.store(false);
        surface_job = nullptr;
    }
}

void make_surface_commands() {
    new WebCommand("job,pads,margin_mm,safe_z,probe_z,feed_mm_min,map", WEBCMD, WU, nullptr, "Surface/Probe", probe_surface);
    new WebCommand("job,map,segment_mm", WEBCMD, WU, nullptr, "Surface/Run", run_surface);
}
