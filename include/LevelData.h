#ifndef LEVELDATA_H
#define LEVELDATA_H

#include <nds.h>
#include <string>
#include <vector>

struct BgmConfig {
  std::string file_path = "";
  u32 sample_rate = 22050;
  bool loop = true;
};

struct BgLayerConfig {
  u8 layer = 3;
  std::string bg_id = "";
  std::string file_path = "";
  u16 width = 256;
  u16 height = 256;
  u8 priority = 3;
  s32 scroll_speed_x = 0;
  s32 scroll_speed_y = 0;
  s32 stream_total_width = 0;  // 0 = standard hardware scroll, >0 = circular DMA chunk streaming
};

struct SpriteAssetConfig {
  std::string sprite_id = "";
  std::string file_path = "";
  u16 width = 32;
  u16 height = 32;
  u16 gfx_slot = 0;
  u16 pal_slot = 0;
  bool keepframes = false;
};

struct PlayerConfig {
  std::string sprite_id = "Player_1";
  s16 start_x = 20;
  s16 start_y = 64;
  s16 speed = 2;
  int lives = 1;
  u16 width = 64;
  u16 height = 64;
  u8 num_frames = 2;
  u16 collider_radius = 16;
  int start_room_id = 0;
};

struct PropSpawnConfig {
  s32 trigger_distance = 0;
  std::string sprite_id = "";
  s16 x = 0;
  s16 y = 0;
  u16 width = 32;
  u16 height = 32;
  u16 collider_radius = 16;
  s32 velocity_x = -60;
  s32 velocity_y = 0;
  int hp = 0;  // 0 = indestructible furniture/obstacle, >0 = destructible prop
};

struct PlatformConfig {
  std::string sprite_id = "Platform";
  s16 x = 0;
  s16 y = 0;
  u16 width = 32;
  u16 height = 16;
  bool is_solid_wall = false;
};

struct EnemySpawnConfig {
  s32 trigger_distance = 0;
  std::string sprite_id = "Menace";
  s16 x = 256;
  s16 y = 80;
  u16 width = 32;
  u16 height = 32;
  u8 num_frames = 4;
  u8 anim_speed = 30;
  u16 collider_radius = 16;
  s32 speed = 50;
  int hp = 40;
  bool homing = true;
  bool is_boss = false;
};

struct RandomSpawnerConfig {
  bool enabled = false;
  std::string sprite_id = "Menace";
  u16 min_interval = 45;
  u16 max_interval = 90;
  u8 max_active = 6;
  s32 min_speed = 35;
  s32 max_speed = 75;
  int hp = 40;
};

enum class ExitSide {
  LEFT,
  RIGHT,
  TOP,
  BOTTOM
};

struct RoomConnection {
  ExitSide side = ExitSide::RIGHT;
  s16 span_min = 0;
  s16 span_max = 192;
  int target_room_id = 0;
  s16 target_x = 16;
  s16 target_y = 144;
};

struct RoomData {
  int id = 0;
  std::string name = "ROOM 0";
  u8 screens_w = 1;  // n1 * 256 px
  u8 screens_h = 1;  // n2 * 192 px
  s32 ground_y = 160;
  bool is_boss_room = false;
  int render_bounds_override = -1;  // -1 = use level default, 0 = false (hide walls/floor/ceiling), 1 = true (render)

  // Optional custom BGM for this room (e.g. Boss Room music); empty = use level default BGM:
  BgmConfig custom_bgm;

  // Room-specific BG1, BG2, BG3 layers (falls back to LevelData::backgrounds if empty):
  std::vector<BgLayerConfig> backgrounds;

  RandomSpawnerConfig spawner;
  std::vector<PlatformConfig> platforms;
  std::vector<PropSpawnConfig> props;
  std::vector<EnemySpawnConfig> enemies;
  std::vector<RoomConnection> connections;

  s32 get_width(void) const { return static_cast<s32>(screens_w) * 256; }
  s32 get_height(void) const { return static_cast<s32>(screens_h) * 192; }
};

struct LevelData {
  std::string name = "STAGE 1-1";
  std::string next_scene = "title";
  u32 target_score = 10;
  u8 sprite_layer_priority = 1;

  // World bounds & camera mode:
  bool free_roam = false;
  s32 world_width = 256;
  s32 world_height = 192;

  // Platformer & gravity mode (e.g. Castlevania level):
  bool platformer = false;
  bool render_bounds = true;  // Whether to render visual sprites for walls, floor, and ceiling (collision always active)
  s32 gravity = 6;           // Vertical acceleration in 1/64 px per frame^2
  s32 jump_velocity = -196;  // Jump impulse in 1/64 px per frame
  s32 ground_y = 160;        // Solid floor Y coordinate in world space (192 - 32 = 160)

  BgmConfig bgm;
  PlayerConfig player;
  RandomSpawnerConfig spawner;

  std::vector<BgLayerConfig> backgrounds;
  std::vector<SpriteAssetConfig> sprite_assets;
  std::vector<PropSpawnConfig> props;
  std::vector<PlatformConfig> platforms;
  std::vector<EnemySpawnConfig> enemies;

  // Metroidvania connected rooms (empty for classic single-room levels):
  std::vector<RoomData> rooms;
};

#endif  // LEVELDATA_H
