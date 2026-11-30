#ifndef ANIMATIONSYSTEM_H
#define ANIMATIONSYSTEM_H

#include <algorithm>
#include <nds.h>
#include <nf_lib.h>

#include "../include/Constants.h"

// ECS:
#include "../include/System.h"

// Components:
#include "../include/AnimationComponent.h"
#include "../include/SpriteComponent.h"

class AnimationSystem : public System {
 public:
  AnimationSystem(void) {
    this->require_component<AnimationComponent>();
    this->require_component<SpriteComponent>();
  }

  void update(void) {
    u32 current_ticks = global_frame_counter;

    for (auto entity : this->get_entities()) {
      if (!entity.is_alive() ||
          !entity.has_component<AnimationComponent>() ||
          !entity.has_component<SpriteComponent>()) {
        continue;
      }

      auto& animation = entity.get_component<AnimationComponent>();
      auto& sprite = entity.get_component<SpriteComponent>();

      if (animation.total_frames == 0 || animation.frame_speed_rate == 0) {
        continue;
      }

      // Calculate frame based on elapsed VBlank frames divided by frame speed duration:
      u32 elapsed_frames = (current_ticks - animation.start_time) / animation.frame_speed_rate;

      // Update NFlib sprite hardware frame.
      // 3D sprites use NF_Set3dSpriteFrame, 2D sprites use NF_SpriteFrame.
      if (sprite.is_3D) {
        if (sprite.id < NF_3DSPRITES && NF_3DSPRITE[sprite.id].inuse) {
          u16 hw_max_frame = NF_3DSPRITE[sprite.id].lastframe;
          u16 hw_total_frames = hw_max_frame + 1;

          if (hw_total_frames <= 1 || animation.first_frame > hw_max_frame) {
            continue;
          }

          u16 avail_frames = hw_total_frames - animation.first_frame;
          u16 effective_frames = std::min(animation.total_frames, avail_frames);

          if (effective_frames <= 1) {
            animation.current_frame = animation.first_frame;
          } else if (animation.is_ping_pong_hold) {
            // Advance 0 -> 1 -> 2 -> 3, wait on 3, then reverse 2 -> 1 -> 0, and repeat:
            static constexpr u32 HOLD_LAST_STEPS = 3;
            u32 n_frames = static_cast<u32>(effective_frames);
            u32 reverse_steps = n_frames - 1;
            u32 cycle_len = n_frames + HOLD_LAST_STEPS + reverse_steps;
            u32 step = elapsed_frames % cycle_len;
            u16 offset = 0;

            if (step < n_frames) {
              offset = static_cast<u16>(step);
            } else if (step < n_frames + HOLD_LAST_STEPS) {
              offset = static_cast<u16>(n_frames - 1);
            } else {
              u32 rev_idx = step - (n_frames + HOLD_LAST_STEPS);
              offset = static_cast<u16>((n_frames - 2) - rev_idx);
            }
            animation.current_frame = animation.first_frame + offset;
          } else if (animation.is_loop) {
            animation.current_frame = animation.first_frame + (elapsed_frames % effective_frames);
          } else {
            u16 offset = (elapsed_frames >= effective_frames)
                             ? (effective_frames - 1)
                             : static_cast<u16>(elapsed_frames);
            animation.current_frame = animation.first_frame + offset;
          }

          NF_Set3dSpriteFrame(sprite.id, animation.current_frame);
        }
      } else {
        if (sprite.screen < 2 && sprite.id < 128 && NF_SPRITEOAM[sprite.screen][sprite.id].created) {
          if (animation.total_frames <= 1) {
            animation.current_frame = animation.first_frame;
          } else if (animation.is_loop) {
            animation.current_frame = animation.first_frame + (elapsed_frames % animation.total_frames);
          } else {
            u16 offset = (elapsed_frames >= animation.total_frames)
                             ? (animation.total_frames - 1)
                             : static_cast<u16>(elapsed_frames);
            animation.current_frame = animation.first_frame + offset;
          }

          NF_SpriteFrame(sprite.screen, sprite.id, animation.current_frame);
        }
      }
    }
  }
};

#endif  // ANIMATIONSYSTEM_H
