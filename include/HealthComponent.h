#ifndef HEALTHCOMPONENT_H
#define HEALTHCOMPONENT_H

#include <nds.h>

struct HealthComponent {
  int health;
  int max_health;
  u16 invincibility_frames;
  u32 last_damage_frame;

  HealthComponent(int health = 100, int max_health = 100, u16 invincibility_frames = 0)
      : health(health),
        max_health(max_health),
        invincibility_frames(invincibility_frames),
        last_damage_frame(0) {}
};

#endif  // HEALTHCOMPONENT_H
