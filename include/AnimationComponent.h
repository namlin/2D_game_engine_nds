#ifndef ANIMATIONCOMPONENT_H
#define ANIMATIONCOMPONENT_H

#include <nds.h>
#include <nf_lib.h>

#include "../include/Constants.h"

struct AnimationComponent {
  u16 total_frames = 0;
  u16 current_frame = 0;
  u16 frame_speed_rate = 0;
  u32 start_time = 0;
  bool is_loop = false;
  u16 first_frame = 0;
  bool is_ping_pong_hold = false;

  AnimationComponent(u16 total_frames = 1, u16 frame_speed_rate = 1,
                     bool is_loop = true, u16 first_frame = 0,
                     bool is_ping_pong_hold = false) {
    this->total_frames = total_frames;
    this->first_frame = first_frame;
    this->current_frame = first_frame;
    this->frame_speed_rate = frame_speed_rate;
    this->is_loop = is_loop;
    this->is_ping_pong_hold = is_ping_pong_hold;
    this->start_time = global_frame_counter;
  }
};

#endif  // ANIMATIONCOMPONENT_H
