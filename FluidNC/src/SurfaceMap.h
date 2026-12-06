#pragma once

class Channel;

// Surface compensation is only applied to cutting motions of a Surface/Run job.
void  make_surface_commands();
bool  surface_map_active();
bool  surface_map_applies_to_current_line();
bool  surface_map_offset(float x, float y, float& offset);
float surface_map_segment_length();
void  surface_map_job_ended(Channel* channel);
