#ifndef ENEMYCOMPONENT_H
#define ENEMYCOMPONENT_H

#include <nds.h>

struct EnemyComponent {
  s32 speed;
  bool homing;
  bool is_boss;

  EnemyComponent(s32 speed = 50, bool homing = true, bool is_boss = false)
      : speed(speed), homing(homing), is_boss(is_boss) {}
};

#endif  // ENEMYCOMPONENT_H
