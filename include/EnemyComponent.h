#ifndef ENEMYCOMPONENT_H
#define ENEMYCOMPONENT_H

#include <nds.h>

struct EnemyComponent {
  s32 speed;
  bool homing;
  bool is_boss;
  u8 boss_phase;
  s32 boss_angle;
  u8 dying_timer;

  EnemyComponent(s32 speed = 50, bool homing = true, bool is_boss = false)
      : speed(speed),
        homing(homing),
        is_boss(is_boss),
        boss_phase(0),
        boss_angle(0),
        dying_timer(0) {}
};

#endif  // ENEMYCOMPONENT_H
