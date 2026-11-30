#ifndef LEVELSCENE_H
#define LEVELSCENE_H

#include <nds.h>
#include <nf_lib.h>
#include <set>
#include <stdio.h>
#include <string>
#include <vector>

#include "Constants.h"
#include "Entity.h"
#include "LevelData.h"
#include "LevelLoader.h"
#include "Scene.h"
#include "TransformComponent.h"

struct BgRuntimeState {
  BgLayerConfig config;
  s32 scroll_x = 0;
  s32 scroll_y = 0;
  s32 last_chunk = 0;
};

class LevelScene : public Scene {
private:
  std::string level_file_path;
  LevelData level_data;

  // Active room state (points to current room in multi-room Metroidvania
  // levels, or nullptr in single-room levels):
  const RoomData *current_room = nullptr;
  int current_room_id = 0;
  s32 active_world_width = 256;
  s32 active_world_height = 192;
  s32 active_ground_y = 176;
  std::string current_bgm_path = "";

  // Boss tracking in boss rooms:
  bool room_has_boss = false;
  int boss_max_hp = 0;

  int player_lives = 3;
  s16 player_speed = 3;
  u16 player_width = PLAYER_WIDTH;
  u16 player_height = PLAYER_HEIGHT;
  bool is_paused = false;

  Entity player;
  s16 player_dir_x = 1;
  s16 player_dir_y = 0;

  // Platformer & gravity state (1/64 subpixel precision):
  s32 player_vy_sub = 0;
  s32 player_y_sub = 0;
  bool is_grounded = false;
  u32 frame_keys_pressed = 0;
  u8 invincibility_timer = 0;
  s16 last_safe_x = 20;
  s16 last_safe_y = 64;

  // Vampire Killer whip attack state:
  bool is_attacking = false;
  u16 attack_timer = 0;
  Entity whip_entity;
  static constexpr u8 WHIP_SPRITE_SLOT = 251;
  static constexpr u16 WHIP_WIDTH = 32;
  static constexpr u16 WHIP_HEIGHT = 8;
  static constexpr s16 WHIP_OFFSET_Y = 12;
  std::set<size_t> whip_hit_entities;

  // Camera position in world coordinates (0,0 in standard auto-scroll levels):
  s32 camera_x = 0;
  s32 camera_y = 0;

  // Level scroll progression (used to trigger furniture/prop and enemy spawns):
  s32 level_scroll_distance = 0;
  size_t next_prop_index = 0;
  size_t next_enemy_index = 0;

  // Enemy management (3D sprite slots 1..10):
  std::vector<u8> free_menace_slots;
  std::vector<Entity> active_menaces;
  u16 menace_spawn_timer = 0;
  u32 menaces_defeated_count = 0;

  // Bullet management (3D sprite slots 11..40):
  std::vector<u8> free_bullet_slots;
  std::vector<Entity> active_bullets;
  u8 shoot_cooldown = 0;

  // Furniture / Prop / Platform / Wall visual management (3D sprite
  // slots 41..250):
  std::vector<u8> free_prop_slots;
  std::vector<Entity> active_props;

  // Background runtime scrolling states:
  std::vector<BgRuntimeState> bg_states;

  u32 last_update_tick = 0;

  const std::vector<BgLayerConfig> &get_active_backgrounds(void) const;
  const std::vector<PlatformConfig> &get_active_platforms(void) const;
  const std::vector<PropSpawnConfig> &get_active_props_config(void) const;
  const std::vector<EnemySpawnConfig> &get_active_enemies_config(void) const;
  const RandomSpawnerConfig &get_active_spawner(void) const;
  bool should_render_bounds(void) const;

  void setup_default_level_data(void);
  void init_3D_sprites(void);
  void setup_level_assets_and_bgs(void);
  void setup_room_backgrounds(void);
  void play_bgm_if_changed(const BgmConfig &bgm);
  const RoomData *find_room(int room_id) const;
  void load_room(int room_id, s16 spawn_x, s16 spawn_y,
                 bool preserve_vy = false);
  bool is_in_door_span(ExitSide side, s32 entity_min, s32 entity_max) const;
  bool segment_overlaps_door(ExitSide side, s32 seg_min, s32 seg_max) const;
  bool check_room_transitions(TransformComponent &transform);
  bool is_over_bottom_exit(s32 player_x) const;
  void spawn_visual_tile(u16 gfx_id, u16 pal_id, s16 x, s16 y, u16 w, u16 h);
  void spawn_platforms(void);
  void cleanup_room_entities(void);
  void cleanup_entities(void);
  void spawn_player(s16 spawn_x, s16 spawn_y);
  void update_camera(void);
  void update_player_input(void);
  void update_platformer_physics(TransformComponent &transform);
  void start_whip_attack(void);
  void update_whip_attack(void);
  void cleanup_whip(void);
  void shoot_bullet(void);
  void update_bullets(void);
  void spawn_scripted_entities(void);
  void spawn_prop(const PropSpawnConfig &cfg);
  void update_props(void);
  void spawn_enemy_from_config(const EnemySpawnConfig &cfg);
  void spawn_random_menace(void);
  void update_menaces(void);
  void update_backgrounds(void);
  void update_ui(void);

public:
  explicit LevelScene(
      const std::string &level_file_path = "levels/stage_1_1.lvl");
  ~LevelScene(void) override = default;

  void on_enter(void) override;
  void on_exit(void) override;
  void process_input(u32 keys_pressed, u32 keys_released, u32 keys_held,
                     touchPosition touch) override;
  void update(float delta_time) override;
  void render(void) override;
};

#endif // LEVELSCENE_H
