#include "../include/LevelScene.h"
#include "../include/Game.h"

static constexpr s32 ROOM_WALL_THICKNESS = 16;
static constexpr s32 ROOM_CEILING_THICKNESS = 16;

LevelScene::LevelScene(const std::string& level_file_path)
    : level_file_path(level_file_path) {
  this->init_3D_sprites();
}

const std::vector<BgLayerConfig>& LevelScene::get_active_backgrounds(void) const {
  if (this->current_room != nullptr) {
    return this->current_room->backgrounds;
  }
  return this->level_data.backgrounds;
}

const std::vector<PlatformConfig>& LevelScene::get_active_platforms(void) const {
  return (this->current_room != nullptr) ? this->current_room->platforms : this->level_data.platforms;
}

const std::vector<PropSpawnConfig>& LevelScene::get_active_props_config(void) const {
  return (this->current_room != nullptr) ? this->current_room->props : this->level_data.props;
}

const std::vector<EnemySpawnConfig>& LevelScene::get_active_enemies_config(void) const {
  return (this->current_room != nullptr) ? this->current_room->enemies : this->level_data.enemies;
}

const RandomSpawnerConfig& LevelScene::get_active_spawner(void) const {
  return (this->current_room != nullptr) ? this->current_room->spawner : this->level_data.spawner;
}

bool LevelScene::should_render_bounds(void) const {
  if (this->current_room != nullptr && this->current_room->render_bounds_override != -1) {
    return this->current_room->render_bounds_override != 0;
  }
  return this->level_data.render_bounds;
}

const RoomData* LevelScene::find_room(int room_id) const {
  for (const auto& room : this->level_data.rooms) {
    if (room.id == room_id) {
      return &room;
    }
  }
  return this->level_data.rooms.empty() ? nullptr : &this->level_data.rooms.front();
}

void LevelScene::play_bgm_if_changed(const BgmConfig& bgm) {
  AudioStreamer* audio_streamer = Game::get_instance()->get_audio_streamer();
  if (audio_streamer == nullptr || bgm.file_path.empty()) {
    return;
  }

  // Keep music streaming continuously if moving between rooms that share the same track:
  if (this->current_bgm_path == bgm.file_path && audio_streamer->is_active()) {
    return;
  }

  this->current_bgm_path = bgm.file_path;
  audio_streamer->play(bgm.file_path, bgm.sample_rate, bgm.loop);
}

void LevelScene::setup_default_level_data(void) {
  this->level_data = LevelData();
  this->level_data.name = "STAGE 1-1";
  this->level_data.next_scene = "title";
  this->level_data.target_score = 10;
  this->level_data.bgm = {"bgm/Cancer_Dancer.raw", 22050, true};

  this->level_data.backgrounds = {
    {3, "bg3", "bg/Stage_1-1", 256, 256, 3, 0, 0, 0},
    {2, "buildings", "bg/buildings", 512, 256, 2, 1, 0, 1024},
    {1, "Front_Beam", "bg/Front_Beam", 256, 256, 0, 3, 0, 0}
  };

  this->level_data.sprite_assets = {
    {"Player_1", "sprite/Player_1", 64, 64, 0, 0, false},
    {"Menace", "sprite/Menace", 32, 32, 1, 1, false},
    {"Player_Bullet", "sprite/Player_Bullet", BULLET_WIDTH, BULLET_HEIGHT, 2, 2, false},
    {"blueball", "sprite/blueball", 64, 64, 3, 3, false}
  };
}

// Initialize pools of 3D sprite hardware slots in NFlib:
void LevelScene::init_3D_sprites(void) {
  srand(0x1337);

  // Pool of available 3D sprite slots for Enemies (slots 1 to 10):
  this->free_menace_slots.clear();
  for (u8 slot = 1; slot <= 10; slot++) {
    this->free_menace_slots.push_back(slot);
  }
  this->active_menaces.clear();
  this->menace_spawn_timer = 20;
  this->menaces_defeated_count = 0;

  // Pool of available 3D sprite slots for Bullets (slots 11 to 40):
  this->free_bullet_slots.clear();
  for (u8 slot = 11; slot <= 40; slot++) {
    this->free_bullet_slots.push_back(slot);
  }
  this->active_bullets.clear();

  // Pool of available 3D sprite slots for Furniture / Props / Platforms / Walls (slots 41 to 250):
  this->free_prop_slots.clear();
  for (u16 slot = 41; slot <= 250; slot++) {
    this->free_prop_slots.push_back(static_cast<u8>(slot));
  }
  this->active_props.clear();

  NF_Sort3dSprites();
}

void LevelScene::setup_level_assets_and_bgs(void) {
  AssetManager* asset_manager = Game::get_instance()->get_asset_manager();

  // Load 3D sprite assets required by this level:
  for (const auto& asset : this->level_data.sprite_assets) {
    asset_manager->load_3d_sprite(
      asset.sprite_id, asset.file_path,
      asset.width, asset.height,
      asset.gfx_slot, asset.pal_slot, asset.keepframes
    );
  }

  this->setup_room_backgrounds();
}

void LevelScene::setup_room_backgrounds(void) {
  AssetManager* asset_manager = Game::get_instance()->get_asset_manager();

  // Delete and hide any previously created tiled backgrounds on Screen 0 layers 1..3:
  for (u8 layer = 1; layer <= 3; layer++) {
    NF_HideBg(0, layer);
    if (NF_TILEDBG_LAYERS[0][layer].created) {
      NF_DeleteTiledBg(0, layer);
    }
  }

  this->bg_states.clear();

  // Load and create each background layer (BG1, BG2, BG3) configured for the active room/level:
  const auto& active_bgs = this->get_active_backgrounds();
  for (const auto& bg : active_bgs) {
    asset_manager->load_tiled_bg(bg.bg_id, bg.file_path, bg.width, bg.height);
    NF_CreateTiledBg(0, bg.layer, bg.bg_id.c_str());

    // Set hardware priority for this background layer:
    if (bg.layer == 1) {
      REG_BG1CNT = (REG_BG1CNT & ~3) | (bg.priority & 3);
    } else if (bg.layer == 2) {
      REG_BG2CNT = (REG_BG2CNT & ~3) | (bg.priority & 3);
    } else if (bg.layer == 3) {
      REG_BG3CNT = (REG_BG3CNT & ~3) | (bg.priority & 3);
    }

    // If this layer uses circular DMA streaming (> 512px wide), initialize its first two 256px chunks:
    if (bg.stream_total_width > 0) {
      u8 map_base = NF_TILEDBG_LAYERS[0][bg.layer].mapbase;
      u8 bg_slot = NF_TILEDBG_LAYERS[0][bg.layer].bgslot;

      if (NF_BUFFER_BGMAP[bg_slot] != nullptr) {
        void* vram_dest0 = reinterpret_cast<void*>(0x06000000 + (map_base * 2048));
        void* vram_dest1 = reinterpret_cast<void*>(0x06000000 + ((map_base + 1) * 2048));
        dmaCopyWords(3, NF_BUFFER_BGMAP[bg_slot], vram_dest0, 2048);
        dmaCopyWords(3, NF_BUFFER_BGMAP[bg_slot] + 2048, vram_dest1, 2048);
      }
    }

    NF_ScrollBg(0, bg.layer, 0, 0);
    NF_ShowBg(0, bg.layer);

    BgRuntimeState state;
    state.config = bg;
    u8 bg_slot = NF_TILEDBG_LAYERS[0][bg.layer].bgslot;
    if (bg_slot < NF_SLOTS_TBG && NF_TILEDBG[bg_slot].width >= 256) {
      state.config.width = NF_TILEDBG[bg_slot].width;
    }
    state.scroll_x = 0;
    state.scroll_y = 0;
    state.last_chunk = 0;
    this->bg_states.push_back(state);
  }

  // Layer 0 (3D Sprites) priority:
  REG_BG0CNT = (REG_BG0CNT & ~3) | (this->level_data.sprite_layer_priority & 3);
}

bool LevelScene::is_in_door_span(ExitSide side, s32 entity_min, s32 entity_max) const {
  if (this->current_room == nullptr) {
    return false;
  }
  for (const auto& conn : this->current_room->connections) {
    if (conn.side == side) {
      // Allow passage if the player fits within the doorway gap (with 4px tolerance):
      if (entity_min >= conn.span_min - 4 && entity_max <= conn.span_max + 4) {
        return true;
      }
    }
  }
  return false;
}

bool LevelScene::segment_overlaps_door(ExitSide side, s32 seg_min, s32 seg_max) const {
  if (this->current_room == nullptr) {
    return false;
  }
  for (const auto& conn : this->current_room->connections) {
    if (conn.side == side) {
      if (seg_max > conn.span_min && seg_min < conn.span_max) {
        return true;
      }
    }
  }
  return false;
}

void LevelScene::spawn_visual_tile(u16 gfx_id, u16 pal_id, s16 x, s16 y, u16 w, u16 h) {
  if (this->free_prop_slots.empty() || gfx_id == 255 || pal_id == 255) {
    return;
  }

  Registry* registry = Game::get_instance()->get_registry();
  u8 slot = this->free_prop_slots.back();
  this->free_prop_slots.pop_back();

  NF_Create3dSprite(slot, gfx_id, pal_id, x - this->camera_x, y - this->camera_y);

  Entity seg = registry->create_entity();
  seg.add_component<TransformComponent>(Vec2f(x, y));
  seg.add_component<SpriteComponent>(0, slot, gfx_id, pal_id, w, h, true, false);

  this->active_props.push_back(seg);
}

void LevelScene::spawn_platforms(void) {
  AssetManager* asset_manager = Game::get_instance()->get_asset_manager();
  bool draw_bounds = this->should_render_bounds();

  // 1. Spawn configured room/level platforms, floors (e.g. BG2_Floor), & interior walls:
  const auto& platforms = this->get_active_platforms();
  for (const auto& plat : platforms) {
    bool is_default_bound_floor = !plat.is_solid_wall &&
                                  (plat.y >= this->active_ground_y) &&
                                  (plat.sprite_id == "Platform");
    if (is_default_bound_floor && !draw_bounds) {
      continue;
    }

    u16 gfx_id = asset_manager->get_gfx_id(plat.sprite_id);
    u16 pal_id = asset_manager->get_pal_id(plat.sprite_id);
    if (gfx_id == 255 || pal_id == 255) {
      continue;
    }

    // Look up the sprite asset's native segment dimensions (e.g. 256x32 for BG2_Floor, 32x16 for Platform, 16x32 for Wall):
    u16 seg_w = (plat.sprite_id == "Wall") ? 16 : 32;
    u16 seg_h = (plat.sprite_id == "Wall") ? 32 : 16;
    for (const auto& asset : this->level_data.sprite_assets) {
      if (asset.sprite_id == plat.sprite_id) {
        seg_w = asset.width;
        seg_h = asset.height;
        break;
      }
    }

    for (s16 offset_y = 0; offset_y < static_cast<s16>(plat.height); offset_y += seg_h) {
      for (s16 offset_x = 0; offset_x < static_cast<s16>(plat.width); offset_x += seg_w) {
        this->spawn_visual_tile(gfx_id, pal_id, plat.x + offset_x, plat.y + offset_y, seg_w, seg_h);
      }
    }
  }

  // 2. In Metroidvania multi-room mode, only render the room's enclosing Stone Ceiling and Left/Right Stone Walls
  //    if draw_bounds is true (collision logic remains active either way):
  if (this->current_room != nullptr && draw_bounds) {
    u16 plat_gfx = asset_manager->get_gfx_id("Platform");
    u16 plat_pal = asset_manager->get_pal_id("Platform");
    u16 wall_gfx = asset_manager->get_gfx_id("Wall");
    u16 wall_pal = asset_manager->get_pal_id("Wall");

    // Top Stone Ceiling (y = 0..16 across 0..active_world_width):
    if (plat_gfx != 255 && plat_pal != 255) {
      for (s32 x = 0; x < this->active_world_width; x += 32) {
        if (!this->segment_overlaps_door(ExitSide::TOP, x, x + 32)) {
          this->spawn_visual_tile(plat_gfx, plat_pal, static_cast<s16>(x), 0, 32, 16);
        }
      }
    }

    // Left Stone Wall (x = 0..16) and Right Stone Wall (x = active_world_width - 16 .. active_world_width):
    if (wall_gfx != 255 && wall_pal != 255) {
      s32 wall_bottom = std::min<s32>(this->active_world_height, this->active_ground_y);
      s16 right_wall_x = static_cast<s16>(this->active_world_width - ROOM_WALL_THICKNESS);

      for (s32 y = ROOM_CEILING_THICKNESS; y < wall_bottom; y += 32) {
        if (!this->segment_overlaps_door(ExitSide::LEFT, y, y + 32)) {
          this->spawn_visual_tile(wall_gfx, wall_pal, 0, static_cast<s16>(y), 16, 32);
        }
        if (!this->segment_overlaps_door(ExitSide::RIGHT, y, y + 32)) {
          this->spawn_visual_tile(wall_gfx, wall_pal, right_wall_x, static_cast<s16>(y), 16, 32);
        }
      }
    }
  }

  NF_Sort3dSprites();
}

void LevelScene::cleanup_whip(void) {
  if (NF_3DSPRITE[WHIP_SPRITE_SLOT].inuse) {
    NF_Delete3dSprite(WHIP_SPRITE_SLOT);
  }

  if (this->whip_entity.is_alive()) {
    this->whip_entity.remove_component<SpriteComponent>();
    this->whip_entity.delete_entity();
  }
  this->whip_entity = Entity();
}

void LevelScene::cleanup_room_entities(void) {
  Registry* registry = Game::get_instance()->get_registry();

  this->cleanup_whip();
  this->is_attacking = false;
  this->attack_timer = 0;
  this->whip_hit_entities.clear();

  for (auto& menace : this->active_menaces) {
    if (menace.has_component<SpriteComponent>()) {
      auto& sprite = menace.get_component<SpriteComponent>();
      u8 slot = sprite.id;

      if (slot < NF_3DSPRITES && NF_3DSPRITE[slot].inuse) {
        NF_Scale3dSprite(slot, 64, 64);
        NF_Delete3dSprite(slot);
      }

      menace.remove_component<SpriteComponent>();
      this->free_menace_slots.push_back(slot);
    }

    menace.delete_entity();
  }
  this->active_menaces.clear();

  for (auto& bullet : this->active_bullets) {
    if (bullet.has_component<SpriteComponent>()) {
      auto& sprite = bullet.get_component<SpriteComponent>();
      u8 slot = sprite.id;

      if (slot < NF_3DSPRITES && NF_3DSPRITE[slot].inuse) {
        NF_Delete3dSprite(slot);
      }

      bullet.remove_component<SpriteComponent>();
      this->free_bullet_slots.push_back(slot);
    }

    bullet.delete_entity();
  }
  this->active_bullets.clear();

  for (auto& prop : this->active_props) {
    if (prop.has_component<SpriteComponent>()) {
      auto& sprite = prop.get_component<SpriteComponent>();
      u8 slot = sprite.id;

      if (slot < NF_3DSPRITES && NF_3DSPRITE[slot].inuse) {
        NF_Delete3dSprite(slot);
      }

      prop.remove_component<SpriteComponent>();
      this->free_prop_slots.push_back(slot);
    }

    prop.delete_entity();
  }
  this->active_props.clear();

  if (registry != nullptr) {
    registry->update();
  }
}

void LevelScene::cleanup_entities(void) {
  if (NF_3DSPRITE[0].inuse) {
    NF_Delete3dSprite(0);
  }

  if (this->player.is_alive()) {
    this->player.remove_component<SpriteComponent>();
    this->player.delete_entity();
  }
  this->player = Entity();

  this->cleanup_room_entities();
}

void LevelScene::load_room(int room_id, s16 spawn_x, s16 spawn_y, bool preserve_vy) {
  const RoomData* room = this->find_room(room_id);
  if (room == nullptr) {
    return;
  }

  this->cleanup_room_entities();

  this->current_room = room;
  this->current_room_id = room->id;
  this->active_world_width = room->get_width();
  this->active_world_height = room->get_height();
  this->active_ground_y = room->ground_y;

  // Set up this room's specific BG1, BG2, and BG3 background layers:
  this->setup_room_backgrounds();

  this->level_scroll_distance = 0;
  this->next_prop_index = 0;
  this->next_enemy_index = 0;
  this->menace_spawn_timer = 30;
  this->room_has_boss = false;
  this->boss_max_hp = 0;

  if (!preserve_vy) {
    this->player_vy_sub = 0;
    this->player_y_sub = 0;
  }

  this->last_safe_x = spawn_x;
  this->last_safe_y = spawn_y;

  if (this->player.is_alive() && this->player.has_component<TransformComponent>()) {
    auto& pt = this->player.get_component<TransformComponent>();
    pt.position.x = spawn_x;
    pt.position.y = spawn_y;
  } else {
    this->spawn_player(spawn_x, spawn_y);
  }

  this->update_camera();
  this->update_backgrounds();

  this->spawn_platforms();
  this->spawn_scripted_entities();

  Registry* registry = Game::get_instance()->get_registry();
  if (registry != nullptr) {
    registry->update();
  }

  // Switch music only if the room specifies a different BGM (e.g. Boss Room music)
  // or if returning from a Boss Room back to the level's default BGM:
  const BgmConfig& target_bgm = (!room->custom_bgm.file_path.empty())
                                    ? room->custom_bgm
                                    : this->level_data.bgm;
  this->play_bgm_if_changed(target_bgm);

  consoleClear();
  this->last_update_tick = 0;
}

void LevelScene::on_enter(void) {
  this->cleanup_entities();
  this->init_3D_sprites();
  this->current_bgm_path.clear();
  this->current_room = nullptr;

  // Load level definition from NitroFS (or fall back to default Stage 1-1 data):
  if (!LevelLoader::load_from_file(this->level_file_path, this->level_data)) {
    this->setup_default_level_data();
  }

  this->setup_level_assets_and_bgs();

  this->player_lives = this->level_data.player.lives;
  this->player_speed = this->level_data.player.speed;
  this->player_width = this->level_data.player.width;
  this->player_height = this->level_data.player.height;
  this->player_dir_x = 1;
  this->player_dir_y = 0;
  this->player_vy_sub = 0;
  this->player_y_sub = 0;
  this->is_grounded = this->level_data.platformer;
  this->frame_keys_pressed = 0;
  this->invincibility_timer = 0;
  this->is_paused = false;

  this->camera_x = 0;
  this->camera_y = 0;
  this->level_scroll_distance = 0;
  this->next_prop_index = 0;
  this->next_enemy_index = 0;

  this->menaces_defeated_count = 0;
  this->menace_spawn_timer = 30;
  this->shoot_cooldown = 0;
  this->is_attacking = false;
  this->attack_timer = 0;
  this->whip_hit_entities.clear();
  this->last_update_tick = 0;
  this->room_has_boss = false;
  this->boss_max_hp = 0;

  this->last_safe_x = this->level_data.player.start_x;
  this->last_safe_y = this->level_data.player.start_y;

  if (!this->level_data.rooms.empty()) {
    // Multi-room Metroidvania mode: start in player.start_room_id
    this->spawn_player(this->last_safe_x, this->last_safe_y);
    this->load_room(this->level_data.player.start_room_id, this->last_safe_x, this->last_safe_y, false);
  } else {
    // Classic single-room mode:
    this->active_world_width = std::max<s32>(SCREEN_WIDTH, this->level_data.world_width);
    this->active_world_height = std::max<s32>(SCREEN_HEIGHT, this->level_data.world_height);
    this->active_ground_y = this->level_data.ground_y;

    this->spawn_platforms();
    this->spawn_player(this->last_safe_x, this->last_safe_y);
    this->update_camera();
    this->update_backgrounds();

    consoleClear();
    this->play_bgm_if_changed(this->level_data.bgm);
  }
}

void LevelScene::on_exit(void) {
  for (u8 layer = 1; layer <= 3; layer++) {
    NF_HideBg(0, layer);
    if (NF_TILEDBG_LAYERS[0][layer].created) {
      NF_DeleteTiledBg(0, layer);
    }
  }

  this->bg_states.clear();
  this->cleanup_entities();
  this->current_room = nullptr;
  this->current_bgm_path.clear();

  // Unload level assets from RAM and 3D VRAM so switching scenes never leaks or fragments memory:
  AssetManager* asset_manager = Game::get_instance()->get_asset_manager();
  if (asset_manager != nullptr) {
    asset_manager->clear_assets();
  }

  // Stop gameplay BGM when leaving the level scene:
  AudioStreamer* audio_streamer = Game::get_instance()->get_audio_streamer();
  if (audio_streamer != nullptr) {
    audio_streamer->stop();
  }

  consoleClear();
}

void LevelScene::process_input(u32 keys_pressed, u32 keys_released, u32 keys_held, touchPosition touch) {
  Game* game = Game::get_instance();
  AudioStreamer* audio_streamer = game->get_audio_streamer();

  this->frame_keys_pressed = keys_pressed;

  // During Gameplay: START button pauses / un-pauses the game:
  if (keys_pressed & KEY_START) {
    this->is_paused = !this->is_paused;

    if (audio_streamer != nullptr) {
      if (this->is_paused) {
        audio_streamer->pause();
      } else {
        audio_streamer->resume();
      }
    }

    return;
  }

  // In a paused state, pressing B returns to the Title Screen:
  if (this->is_paused) {
    if (keys_pressed & KEY_B) {
      game->get_scene_manager()->switch_to("title");
    }
    return;
  }

  // Update ControllerManager's key states:
  game->controller_manager->update();

  // Touch Screen / Mouse Events:
  if (keys_held & KEY_TOUCH) {
    game->controller_manager->set_mouse_position(touch.px, touch.py);
  }

  if (keys_pressed & KEY_TOUCH) {
    game->controller_manager->set_mouse_position(touch.px, touch.py);
    game->controller_manager->set_mouse_button_down(KEY_TOUCH);
  }

  if (keys_released & KEY_TOUCH) {
    game->controller_manager->set_mouse_position(touch.px, touch.py);
    game->controller_manager->set_mouse_button_up(KEY_TOUCH);
  }
}

void LevelScene::update(float delta_time) {
  if (this->is_paused) {
    this->update_ui();
    return;
  }

  Game* game = Game::get_instance();
  Registry* registry = game->get_registry();
  EventManager* event_manager = game->get_event_manager();

  // Update the engine systems:
  event_manager->reset();
  registry->get_system<DamageSystem>().subscribe_to_collision_event(*event_manager);

  registry->update();

  // If player died (health reached 0), return to title screen:
  if (!this->player.is_alive()) {
    game->get_scene_manager()->switch_to("title");
    return;
  }

  // Sync player_lives and invincibility blinking timer from HealthComponent:
  if (this->player.has_component<HealthComponent>()) {
    const auto& health = this->player.get_component<HealthComponent>();
    this->player_lives = health.health;
    if (health.last_damage_frame > 0 &&
        (global_frame_counter - health.last_damage_frame < health.invincibility_frames)) {
      this->invincibility_timer = static_cast<u8>(
          health.invincibility_frames - (global_frame_counter - health.last_damage_frame));
    } else {
      this->invincibility_timer = 0;
    }
  }

  // Check victory condition:
  // In a multi-room level with a Boss Room, defeating the Boss clears the level!
  if (this->current_room != nullptr && this->current_room->is_boss_room && this->room_has_boss) {
    bool boss_alive = false;
    for (const auto& enemy : this->active_menaces) {
      if (enemy.is_alive() && enemy.has_component<EnemyComponent>() &&
          enemy.get_component<EnemyComponent>().is_boss) {
        boss_alive = true;
        break;
      }
    }
    if (!boss_alive) {
      game->get_scene_manager()->switch_to(this->level_data.next_scene);
      return;
    }
  } else if (this->level_data.rooms.empty() &&
             this->level_data.target_score > 0 &&
             this->menaces_defeated_count >= this->level_data.target_score) {
    game->get_scene_manager()->switch_to(this->level_data.next_scene);
    return;
  }

  // Handle player movement, room transitions, boundary clamping, camera tracking, and shooting:
  this->update_player_input();
  this->update_camera();

  // Advance level scroll distance and update background layers:
  this->level_scroll_distance++;
  this->update_backgrounds();

  // Spawn any scripted furniture/props or enemies triggered at current scroll distance:
  this->spawn_scripted_entities();

  // Add newly spawned entities to systems before running system updates:
  registry->update();

  registry->get_system<AnimationSystem>().update();
  registry->get_system<CollisionSystem>().update(*event_manager);
  registry->get_system<MovementSystem>().update(delta_time);

  // If collision in this frame reduced player health to 0, return to title screen:
  if (!this->player.is_alive()) {
    game->get_scene_manager()->switch_to("title");
    return;
  }

  if (this->player.has_component<HealthComponent>()) {
    const auto& health = this->player.get_component<HealthComponent>();
    this->player_lives = health.health;
    if (health.last_damage_frame > 0 &&
        (global_frame_counter - health.last_damage_frame < health.invincibility_frames)) {
      this->invincibility_timer = static_cast<u8>(
          health.invincibility_frames - (global_frame_counter - health.last_damage_frame));
    } else {
      this->invincibility_timer = 0;
    }
  }

  // Update furniture/props, enemy spawns & homing, and bullets:
  this->update_props();
  this->update_menaces();
  this->update_bullets();

  // Flush entity removals/additions before rendering:
  registry->update();

  // Update bottom screen stats:
  this->update_ui();
}

void LevelScene::update_camera(void) {
  if (!this->level_data.free_roam || !this->player.has_component<TransformComponent>()) {
    this->camera_x = 0;
    this->camera_y = 0;
    return;
  }

  const auto& transform = this->player.get_component<TransformComponent>();

  s32 target_cam_x = transform.position.x + (this->player_width / 2) - (SCREEN_WIDTH / 2);
  s32 target_cam_y = transform.position.y + (this->player_height / 2) - (SCREEN_HEIGHT / 2);

  s32 max_cam_x = std::max<s32>(0, this->active_world_width - SCREEN_WIDTH);
  s32 max_cam_y = std::max<s32>(0, this->active_world_height - SCREEN_HEIGHT);

  this->camera_x = std::clamp(target_cam_x, static_cast<s32>(0), max_cam_x);
  this->camera_y = std::clamp(target_cam_y, static_cast<s32>(0), max_cam_y);
}

static inline s32 wrap_coord(s32 value, s32 modulus) {
  if (modulus <= 0) {
    return 0;
  }
  s32 rem = value % modulus;
  return (rem < 0) ? (rem + modulus) : rem;
}

void LevelScene::update_backgrounds(void) {
  static constexpr s32 CHUNK_WIDTH = 256;

  for (auto& bg : this->bg_states) {
    if (this->level_data.free_roam) {
      // Camera-driven omnidirectional scrolling (with parallax factor):
      bg.scroll_x = (this->camera_x * bg.config.scroll_speed_x) / 2;
      bg.scroll_y = (this->camera_y * bg.config.scroll_speed_y) / 2;
    } else {
      // Automatic directional scrolling:
      bg.scroll_x += bg.config.scroll_speed_x;
      bg.scroll_y += bg.config.scroll_speed_y;
    }

    s32 wrap_h = (bg.config.height > 0) ? bg.config.height : 256;
    s32 hw_scroll_y = wrap_coord(bg.scroll_y, wrap_h);

    if (bg.config.stream_total_width > 0) {
      // Circular buffer DMA streaming for maps wider than 512px (supports both left & right scrolling):
      s32 wrapped_x = wrap_coord(bg.scroll_x, bg.config.stream_total_width);
      s32 total_chunks = bg.config.stream_total_width / CHUNK_WIDTH;
      s32 current_chunk = wrapped_x / CHUNK_WIDTH;

      if (current_chunk != bg.last_chunk && total_chunks > 0) {
        bg.last_chunk = current_chunk;

        u8 target_block = (current_chunk % 2 == 0) ? 1 : 0;
        s32 upcoming_chunk = (current_chunk + 1) % total_chunks;

        u8 map_base = NF_TILEDBG_LAYERS[0][bg.config.layer].mapbase;
        void* vram_dest = reinterpret_cast<void*>(0x06000000 + ((map_base + target_block) * 2048));

        u8 bg_slot = NF_TILEDBG_LAYERS[0][bg.config.layer].bgslot;
        const void* ram_src = reinterpret_cast<const void*>(NF_BUFFER_BGMAP[bg_slot] + (upcoming_chunk * 2048));

        dmaCopyWords(3, ram_src, vram_dest, 2048);
      }

      NF_ScrollBg(0, bg.config.layer, wrapped_x % 512, hw_scroll_y);
    } else {
      // Standard hardware wrapping scroll in both X and Y:
      s32 wrap_w = (bg.config.width > 0) ? bg.config.width : 256;
      s32 hw_scroll_x = wrap_coord(bg.scroll_x, wrap_w);
      NF_ScrollBg(0, bg.config.layer, hw_scroll_x, hw_scroll_y);
    }
  }
}

void LevelScene::render(void) {
  Registry* registry = Game::get_instance()->get_registry();
  // Update 2D/3D sprite positions in NFlib buffers relative to camera:
  registry->get_system<RenderSystem>().update(this->camera_x, this->camera_y);

  // Blink player sprite during invincibility frames:
  if (this->invincibility_timer > 0 && NF_3DSPRITE[0].inuse) {
    NF_Show3dSprite(0, (this->invincibility_timer % 4) < 2);
  }

  NF_Draw3dSprites();
}

void LevelScene::spawn_player(s16 spawn_x, s16 spawn_y) {
  Game* game = Game::get_instance();
  Registry* registry = game->get_registry();
  AssetManager* asset_manager = game->get_asset_manager();

  if (this->player.has_component<SpriteComponent>()) {
    this->player.remove_component<SpriteComponent>();
  }
  if (this->player.is_alive()) {
    this->player.delete_entity();
  }
  registry->update();

  const std::string& sprite_id = this->level_data.player.sprite_id;
  u16 player_gfx_id = asset_manager->get_gfx_id(sprite_id);
  u16 player_pal_id = asset_manager->get_pal_id(sprite_id);

  if (NF_3DSPRITE[0].inuse) {
    NF_Delete3dSprite(0);
  }

  s16 screen_x = static_cast<s16>(spawn_x - this->camera_x);
  s16 screen_y = static_cast<s16>(spawn_y - this->camera_y);

  NF_Create3dSprite(0, player_gfx_id, player_pal_id, screen_x, screen_y);
  if (this->level_data.platformer && this->player_dir_x < 0) {
    NF_Rotate3dSprite(0, 0, 256, 0);
  }

  this->player = registry->create_entity();
  if (this->level_data.platformer && this->level_data.player.num_frames >= 4) {
    // Platformer character with Frame 0 = Idle and Frames 1..(N-1) = Walking loop (14 frames per step):
    this->player.add_component<AnimationComponent>(1, 14, true, 0);
  } else if (this->level_data.player.num_frames > 1) {
    this->player.add_component<AnimationComponent>(this->level_data.player.num_frames, 8, true, 0);
  }
  this->player.add_component<TransformComponent>(Vec2f(spawn_x, spawn_y));
  this->player.add_component<SpriteComponent>(
    0,                     // Screen (0 = Top Screen)
    0,                     // 3D Sprite hardware slot ID
    player_gfx_id,         // Loaded GFX RAM/VRAM slot
    player_pal_id,         // Loaded Palette RAM/VRAM slot
    this->player_width,    // Width
    this->player_height,   // Height
    true,                  // is_3D
    false                  // is_rotscale
  );

  this->player.add_component<CircleColliderComponent>(
    this->level_data.player.collider_radius,
    this->player_width,
    this->player_height
  );
  this->player.add_component<HealthComponent>(this->player_lives, this->player_lives, 60);

  registry->update();

  NF_Sort3dSprites();
}

void LevelScene::spawn_scripted_entities(void) {
  const auto& props_cfg = this->get_active_props_config();
  while (this->next_prop_index < props_cfg.size()) {
    const auto& prop_cfg = props_cfg[this->next_prop_index];
    if (prop_cfg.trigger_distance > this->level_scroll_distance) {
      break;
    }
    this->spawn_prop(prop_cfg);
    this->next_prop_index++;
  }

  const auto& enemies_cfg = this->get_active_enemies_config();
  while (this->next_enemy_index < enemies_cfg.size()) {
    const auto& enemy_cfg = enemies_cfg[this->next_enemy_index];
    if (enemy_cfg.trigger_distance > this->level_scroll_distance) {
      break;
    }
    this->spawn_enemy_from_config(enemy_cfg);
    this->next_enemy_index++;
  }
}

void LevelScene::spawn_prop(const PropSpawnConfig& cfg) {
  if (this->free_prop_slots.empty()) {
    return;
  }

  Game* game = Game::get_instance();
  Registry* registry = game->get_registry();
  AssetManager* asset_manager = game->get_asset_manager();

  u16 gfx_id = asset_manager->get_gfx_id(cfg.sprite_id);
  u16 pal_id = asset_manager->get_pal_id(cfg.sprite_id);
  if (gfx_id == 255 || pal_id == 255) {
    return;
  }

  u8 slot = this->free_prop_slots.back();
  this->free_prop_slots.pop_back();

  NF_Create3dSprite(slot, gfx_id, pal_id, cfg.x - this->camera_x, cfg.y - this->camera_y);

  Entity prop = registry->create_entity();
  prop.add_component<TransformComponent>(Vec2f(cfg.x, cfg.y));
  prop.add_component<RigidBodyComponent>(Vec2f(cfg.velocity_x, cfg.velocity_y));
  prop.add_component<SpriteComponent>(
    0, slot, gfx_id, pal_id, cfg.width, cfg.height, true, false
  );
  prop.add_component<CircleColliderComponent>(cfg.collider_radius, cfg.width, cfg.height);

  bool destructible = (cfg.hp > 0);
  prop.add_component<PropComponent>(destructible, true);

  if (destructible) {
    prop.add_component<HealthComponent>(cfg.hp, cfg.hp);
  }

  this->active_props.push_back(prop);
  NF_Sort3dSprites();
}

void LevelScene::update_props(void) {
  Registry* registry = Game::get_instance()->get_registry();
  s32 max_w = this->active_world_width;
  s32 max_h = this->active_world_height;

  for (auto it = this->active_props.begin(); it != this->active_props.end(); ) {
    Entity prop = *it;

    if (registry->is_entity_to_remove(prop) || !prop.has_component<TransformComponent>()) {
      if (prop.has_component<SpriteComponent>()) {
        auto& sprite = prop.get_component<SpriteComponent>();
        u8 slot = sprite.id;
        if (slot < NF_3DSPRITES && NF_3DSPRITE[slot].inuse) {
          NF_Delete3dSprite(slot);
        }
        prop.remove_component<SpriteComponent>();
        this->free_prop_slots.push_back(slot);
      }
      it = this->active_props.erase(it);
      continue;
    }

    auto& transform = prop.get_component<TransformComponent>();
    if (transform.position.x < -64 || transform.position.x > max_w + 64 ||
        transform.position.y < -64 || transform.position.y > max_h + 64) {
      if (prop.has_component<SpriteComponent>()) {
        auto& sprite = prop.get_component<SpriteComponent>();
        u8 slot = sprite.id;
        if (slot < NF_3DSPRITES && NF_3DSPRITE[slot].inuse) {
          NF_Delete3dSprite(slot);
        }
        prop.remove_component<SpriteComponent>();
        this->free_prop_slots.push_back(slot);
      }
      prop.delete_entity();
      it = this->active_props.erase(it);
      continue;
    }

    ++it;
  }
}

bool LevelScene::is_over_bottom_exit(s32 player_x) const {
  return this->is_in_door_span(ExitSide::BOTTOM, player_x, player_x + this->player_width);
}

bool LevelScene::check_room_transitions(TransformComponent& transform) {
  if (this->current_room == nullptr) {
    return false;
  }

  s32 p_w = static_cast<s32>(this->player_width);
  s32 p_h = static_cast<s32>(this->player_height);
  s32 px_min = transform.position.x;
  s32 px_max = transform.position.x + p_w;
  s32 py_min = transform.position.y;
  s32 py_max = transform.position.y + p_h;

  for (const auto& conn : this->current_room->connections) {
    if (conn.side == ExitSide::LEFT) {
      if (px_min <= 2 && py_min >= conn.span_min - 4 && py_max <= conn.span_max + 4) {
        this->load_room(conn.target_room_id, conn.target_x, conn.target_y, false);
        return true;
      }
    } else if (conn.side == ExitSide::RIGHT) {
      if (px_max >= this->active_world_width - 2 && py_min >= conn.span_min - 4 && py_max <= conn.span_max + 4) {
        this->load_room(conn.target_room_id, conn.target_x, conn.target_y, false);
        return true;
      }
    } else if (conn.side == ExitSide::TOP) {
      if (py_min <= 2 && px_min >= conn.span_min - 4 && px_max <= conn.span_max + 4) {
        this->load_room(conn.target_room_id, conn.target_x, conn.target_y, true);
        return true;
      }
    } else if (conn.side == ExitSide::BOTTOM) {
      if (py_max >= this->active_world_height - 2 && px_min >= conn.span_min - 4 && px_max <= conn.span_max + 4) {
        this->load_room(conn.target_room_id, conn.target_x, conn.target_y, true);
        return true;
      }
    }
  }

  return false;
}

void LevelScene::update_platformer_physics(TransformComponent& transform) {
  s32 p_w = static_cast<s32>(this->player_width);
  s32 p_h = static_cast<s32>(this->player_height);

  // Jump or Drop-Through input when grounded:
  bool jump_pressed = (this->frame_keys_pressed & (KEY_B | KEY_A | KEY_UP)) != 0;
  bool jump_held = (keys & (KEY_B | KEY_A | KEY_UP)) != 0;

  if (this->is_grounded && jump_pressed) {
    if ((keys & KEY_DOWN) &&
        (transform.position.y + p_h < this->active_ground_y ||
         this->is_over_bottom_exit(transform.position.x))) {
      // Drop down through one-way elevated platform or bottom room exit:
      transform.position.y += 4;
      this->is_grounded = false;
      this->player_vy_sub = 64;
      this->player_y_sub = 0;
    } else {
      // Castlevania jump impulse:
      this->player_vy_sub = this->level_data.jump_velocity;
      this->player_y_sub = 0;
      this->is_grounded = false;
    }
  }

  // Variable jump height when releasing jump button mid-ascent:
  if (!jump_held && this->player_vy_sub < -64) {
    this->player_vy_sub = -64;
  }

  // Apply gravity acceleration (terminal velocity = 160 subpx/frame = 2.5 px/frame):
  this->player_vy_sub = std::min<s32>(this->player_vy_sub + this->level_data.gravity, 160);
  this->player_y_sub += this->player_vy_sub;

  s32 dy = this->player_y_sub / 64;
  this->player_y_sub %= 64;

  s32 prev_top = transform.position.y;
  s32 prev_bottom = transform.position.y + p_h;
  transform.position.y += dy;
  s32 new_top = transform.position.y;
  s32 new_bottom = transform.position.y + p_h;

  const auto& platforms = this->get_active_platforms();

  // Check head bonk against solid ceiling or solid interior walls when moving upward:
  if (this->player_vy_sub < 0) {
    if (this->current_room != nullptr &&
        new_top < ROOM_CEILING_THICKNESS &&
        !this->is_in_door_span(ExitSide::TOP, transform.position.x, transform.position.x + p_w)) {
      transform.position.y = ROOM_CEILING_THICKNESS;
      new_top = ROOM_CEILING_THICKNESS;
      new_bottom = new_top + p_h;
      this->player_vy_sub = 0;
      this->player_y_sub = 0;
    }

    for (const auto& plat : platforms) {
      if (!plat.is_solid_wall) {
        continue;
      }
      s32 plat_left = plat.x;
      s32 plat_right = plat.x + static_cast<s32>(plat.width);
      s32 plat_bottom = plat.y + static_cast<s32>(plat.height);

      bool horiz_overlap = (transform.position.x + p_w > plat_left + 2) &&
                           (transform.position.x < plat_right - 2);
      if (horiz_overlap && prev_top >= plat_bottom - 4 && new_top < plat_bottom) {
        transform.position.y = plat_bottom;
        new_top = plat_bottom;
        new_bottom = new_top + p_h;
        this->player_vy_sub = 0;
        this->player_y_sub = 0;
        break;
      }
    }
  }

  bool landed = false;

  // Check landing on elevated platforms when falling or standing:
  if (this->player_vy_sub >= 0) {
    for (const auto& plat : platforms) {
      s32 plat_left = plat.x;
      s32 plat_right = plat.x + static_cast<s32>(plat.width);
      s32 plat_top = plat.y;

      bool horiz_overlap = (transform.position.x + p_w > plat_left + 2) &&
                           (transform.position.x < plat_right - 2);

      if (horiz_overlap && prev_bottom <= plat_top + 4 && new_bottom >= plat_top) {
        transform.position.y = plat_top - p_h;
        new_bottom = plat_top;
        this->player_vy_sub = 0;
        this->player_y_sub = 0;
        landed = true;
        break;
      }
    }
  }

  // Check landing on solid floor (active_ground_y), unless dropping through a bottom room exit:
  if (!this->is_over_bottom_exit(transform.position.x) &&
      transform.position.y + p_h >= this->active_ground_y) {
    transform.position.y = this->active_ground_y - p_h;
    this->player_vy_sub = 0;
    this->player_y_sub = 0;
    landed = true;
  }

  this->is_grounded = landed;
}

void LevelScene::start_whip_attack(void) {
  this->cleanup_whip();
  this->is_attacking = true;
  this->attack_timer = 0;
  this->whip_hit_entities.clear();
}

void LevelScene::update_whip_attack(void) {
  static constexpr u16 ATTACK_F1_END = 9;        // Ticks 0..8: Hugh Attack Frame 1 (sheet index 4)
  static constexpr u16 ATTACK_F2_END = 18;       // Ticks 9..17: Hugh Attack Frame 2 (sheet index 5)
  static constexpr u16 WHIP_SUBFRAME_TICKS = 7;  // 7 ticks per whip frame * 3 frames = 21 ticks for Hugh Attack Frame 3
  static constexpr u16 ATTACK_F3_END = ATTACK_F2_END + (3 * WHIP_SUBFRAME_TICKS);  // Tick 39

  if (!this->is_attacking) {
    return;
  }

  if (!this->player.is_alive() || !this->player.has_component<TransformComponent>()) {
    this->cleanup_whip();
    this->is_attacking = false;
    return;
  }

  // Update Hugh's attack frame (indices 4, 5, 6 in his 7-frame sheet):
  if (this->player.has_component<AnimationComponent>()) {
    auto& anim = this->player.get_component<AnimationComponent>();
    u16 hugh_attack_frame = 6;
    if (this->attack_timer < ATTACK_F1_END) {
      hugh_attack_frame = 4;
    } else if (this->attack_timer < ATTACK_F2_END) {
      hugh_attack_frame = 5;
    } else {
      hugh_attack_frame = 6;
    }
    anim.first_frame = hugh_attack_frame;
    anim.total_frames = 1;
    anim.current_frame = hugh_attack_frame;
  }

  // The Vampire Killer whip only appears during Hugh's 3rd attack frame (index 6):
  if (this->attack_timer >= ATTACK_F2_END && this->attack_timer < ATTACK_F3_END) {
    const auto& pt = this->player.get_component<TransformComponent>();

    // Appear at the edge of the direction Hugh is pointing, 18 pixels down from his top:
    s16 whip_x = (this->player_dir_x >= 0)
                     ? static_cast<s16>(pt.position.x + this->player_width)
                     : static_cast<s16>(pt.position.x - WHIP_WIDTH);
    s16 whip_y = static_cast<s16>(pt.position.y + WHIP_OFFSET_Y);

    if (!this->whip_entity.is_alive()) {
      Game* game = Game::get_instance();
      Registry* registry = game->get_registry();
      AssetManager* asset_manager = game->get_asset_manager();

      u16 whip_gfx = asset_manager->get_gfx_id("Vampire_Killer");
      u16 whip_pal = asset_manager->get_pal_id("Vampire_Killer");

      if (whip_gfx != 255 && whip_pal != 255) {
        if (NF_3DSPRITE[WHIP_SPRITE_SLOT].inuse) {
          NF_Delete3dSprite(WHIP_SPRITE_SLOT);
        }

        NF_Create3dSprite(WHIP_SPRITE_SLOT, whip_gfx, whip_pal,
                          whip_x - this->camera_x, whip_y - this->camera_y);
        NF_Rotate3dSprite(WHIP_SPRITE_SLOT, 0, (this->player_dir_x < 0) ? 256 : 0, 0);

        this->whip_entity = registry->create_entity();
        this->whip_entity.add_component<TransformComponent>(Vec2f(whip_x, whip_y));
        this->whip_entity.add_component<SpriteComponent>(
          0, WHIP_SPRITE_SLOT, whip_gfx, whip_pal, WHIP_WIDTH, WHIP_HEIGHT, true, false
        );

        NF_Sort3dSprites();
      }
    } else if (this->whip_entity.has_component<TransformComponent>()) {
      auto& whip_t = this->whip_entity.get_component<TransformComponent>();
      whip_t.position.x = whip_x;
      whip_t.position.y = whip_y;
      if (NF_3DSPRITE[WHIP_SPRITE_SLOT].inuse) {
        NF_Rotate3dSprite(WHIP_SPRITE_SLOT, 0, (this->player_dir_x < 0) ? 256 : 0, 0);
      }
    }

    // Transition whip through its 3 frames (0 -> 1 -> 2) as Hugh's 3rd attack frame progresses:
    u16 whip_frame = (this->attack_timer - ATTACK_F2_END) / WHIP_SUBFRAME_TICKS;
    if (whip_frame > 2) {
      whip_frame = 2;
    }
    if (NF_3DSPRITE[WHIP_SPRITE_SLOT].inuse &&
        whip_frame <= NF_3DSPRITE[WHIP_SPRITE_SLOT].lastframe) {
      NF_Set3dSpriteFrame(WHIP_SPRITE_SLOT, whip_frame);
    }

    // Check melee hitbox overlap of Vampire Killer (32x8) against enemies and destructible props:
    s32 wx_min = whip_x;
    s32 wx_max = whip_x + WHIP_WIDTH;
    s32 wy_min = whip_y;
    s32 wy_max = whip_y + WHIP_HEIGHT;

    for (auto& enemy : this->active_menaces) {
      if (!enemy.is_alive() || !enemy.has_component<TransformComponent>() ||
          !enemy.has_component<HealthComponent>()) {
        continue;
      }
      if (enemy.has_component<EnemyComponent>() &&
          enemy.get_component<EnemyComponent>().dying_timer > 0) {
        continue;
      }
      if (this->whip_hit_entities.find(enemy.get_id()) != this->whip_hit_entities.end()) {
        continue;
      }

      const auto& et = enemy.get_component<TransformComponent>();
      u16 ew = MENACE_WIDTH;
      u16 eh = MENACE_HEIGHT;
      if (enemy.has_component<SpriteComponent>()) {
        ew = enemy.get_component<SpriteComponent>().width;
        eh = enemy.get_component<SpriteComponent>().height;
      }

      if (wx_max > et.position.x && wx_min < et.position.x + ew &&
          wy_max > et.position.y && wy_min < et.position.y + eh) {
        this->whip_hit_entities.insert(enemy.get_id());
        auto& health = enemy.get_component<HealthComponent>();
        health.health -= 40;
        if (health.health <= 0) {
          health.health = 0;
          if (enemy.has_component<EnemyComponent>()) {
            auto& ec = enemy.get_component<EnemyComponent>();
            if (ec.dying_timer == 0) {
              ec.dying_timer = 30;
              enemy.remove_component<CircleColliderComponent>();
            }
          } else {
            enemy.delete_entity();
          }
        }
      }
    }

    for (auto& prop : this->active_props) {
      if (!prop.is_alive() || !prop.has_component<PropComponent>() ||
          !prop.has_component<TransformComponent>() || !prop.has_component<HealthComponent>()) {
        continue;
      }
      if (!prop.get_component<PropComponent>().is_destructible) {
        continue;
      }
      if (this->whip_hit_entities.find(prop.get_id()) != this->whip_hit_entities.end()) {
        continue;
      }

      const auto& pr_t = prop.get_component<TransformComponent>();
      u16 pw = 32;
      u16 ph = 32;
      if (prop.has_component<SpriteComponent>()) {
        pw = prop.get_component<SpriteComponent>().width;
        ph = prop.get_component<SpriteComponent>().height;
      }

      if (wx_max > pr_t.position.x && wx_min < pr_t.position.x + pw &&
          wy_max > pr_t.position.y && wy_min < pr_t.position.y + ph) {
        this->whip_hit_entities.insert(prop.get_id());
        auto& health = prop.get_component<HealthComponent>();
        health.health -= 40;
        if (health.health <= 0) {
          health.health = 0;
          prop.delete_entity();
        }
      }
    }
  }

  this->attack_timer++;
  if (this->attack_timer >= ATTACK_F3_END) {
    this->cleanup_whip();
    this->is_attacking = false;
    this->attack_timer = 0;

    if (this->player.has_component<AnimationComponent>()) {
      auto& anim = this->player.get_component<AnimationComponent>();
      anim.first_frame = 0;
      anim.total_frames = 1;
      anim.current_frame = 0;
    }
  }
}

void LevelScene::update_player_input(void) {
  if (!this->player.has_component<TransformComponent>()) {
    return;
  }

  ControllerManager* controller_manager = Game::get_instance()->controller_manager;
  auto& transform = this->player.get_component<TransformComponent>();

  s32 p_w = static_cast<s32>(this->player_width);
  s32 p_h = static_cast<s32>(this->player_height);
  s16 move_dx = 0;
  s16 move_dy = 0;

  // Apply horizontal movement (locked while Hugh is performing a whip attack in platformer mode):
  bool can_move_horizontally = !(this->level_data.platformer && this->is_attacking);

  if (can_move_horizontally) {
    if (controller_manager->is_action_activated("Move Left") || (keys & KEY_LEFT)) {
      transform.position.x -= this->player_speed;
      move_dx -= 1;
    }

    if (controller_manager->is_action_activated("Move Right") || (keys & KEY_RIGHT)) {
      transform.position.x += this->player_speed;
      move_dx += 1;
    }
  }

  // Horizontal collision against interior solid WALLs:
  const auto& platforms = this->get_active_platforms();
  for (const auto& plat : platforms) {
    if (!plat.is_solid_wall) {
      continue;
    }
    s32 plat_left = plat.x;
    s32 plat_right = plat.x + static_cast<s32>(plat.width);
    s32 plat_top = plat.y;
    s32 plat_bottom = plat.y + static_cast<s32>(plat.height);

    bool vert_overlap = (transform.position.y + p_h > plat_top + 2) &&
                        (transform.position.y < plat_bottom - 2);
    if (vert_overlap &&
        transform.position.x + p_w > plat_left &&
        transform.position.x < plat_right) {
      if (move_dx > 0) {
        transform.position.x = plat_left - p_w;
      } else if (move_dx < 0) {
        transform.position.x = plat_right;
      }
    }
  }

  // Horizontal collision against the room's enclosing Left and Right Stone Walls
  // (blocks the player at 16px wall thickness unless aligned with an open DOOR gap):
  if (this->current_room != nullptr) {
    if (transform.position.x < ROOM_WALL_THICKNESS &&
        !this->is_in_door_span(ExitSide::LEFT, transform.position.y, transform.position.y + p_h)) {
      transform.position.x = ROOM_WALL_THICKNESS;
    }

    s32 right_wall_inner = this->active_world_width - ROOM_WALL_THICKNESS;
    if (transform.position.x + p_w > right_wall_inner &&
        !this->is_in_door_span(ExitSide::RIGHT, transform.position.y, transform.position.y + p_h)) {
      transform.position.x = right_wall_inner - p_w;
    }
  }

  if (this->level_data.platformer) {
    // Only flip Hugh's facing direction when not mid-whip swing:
    if (move_dx != 0 && !this->is_attacking) {
      this->player_dir_x = move_dx;
      this->player_dir_y = 0;
      if (NF_3DSPRITE[0].inuse) {
        NF_Rotate3dSprite(0, 0, (this->player_dir_x < 0) ? 256 : 0, 0);
      }
    }

    // Switch between Idle (frame 0) and Walking loop (frames 1..3) when not attacking:
    if (!this->is_attacking &&
        this->player.has_component<AnimationComponent>() &&
        this->level_data.player.num_frames >= 4) {
      auto& anim = this->player.get_component<AnimationComponent>();
      if (move_dx != 0) {
        if (anim.first_frame != 1) {
          anim.first_frame = 1;
          anim.total_frames = 3;
          anim.current_frame = 1;
          anim.start_time = global_frame_counter;
        }
      } else {
        if (anim.first_frame != 0) {
          anim.first_frame = 0;
          anim.total_frames = 1;
          anim.current_frame = 0;
        }
      }
    }

    this->update_platformer_physics(transform);
    this->update_whip_attack();
  } else {
    // Non-platformer vertical movement (top-down / shmup / free-roam):
    if (controller_manager->is_action_activated("Move Up") || (keys & KEY_UP)) {
      transform.position.y -= this->player_speed;
      move_dy -= 1;
    }

    if (controller_manager->is_action_activated("Move Down") || (keys & KEY_DOWN)) {
      transform.position.y += this->player_speed;
      move_dy += 1;
    }

    if (this->level_data.free_roam && (move_dx != 0 || move_dy != 0)) {
      this->player_dir_x = move_dx;
      this->player_dir_y = move_dy;
    }
  }

  // Check if the player walked/jumped through an open room doorway connection:
  if (this->check_room_transitions(transform)) {
    return;
  }

  // Clamp player position to active room/world outer boundaries:
  s32 limit_w = this->active_world_width;
  s32 limit_h = this->active_world_height;

  if (transform.position.x < 0) {
    transform.position.x = 0;
  } else if (transform.position.x > limit_w - p_w) {
    transform.position.x = limit_w - p_w;
  }

  if (transform.position.y < 0) {
    transform.position.y = 0;
    if (this->level_data.platformer && this->player_vy_sub < 0) {
      this->player_vy_sub = 0;
    }
  } else if (transform.position.y > limit_h - p_h) {
    transform.position.y = limit_h - p_h;
  }

  this->last_safe_x = static_cast<s16>(transform.position.x);
  this->last_safe_y = static_cast<s16>(transform.position.y);

  // Handle shooting / Vampire Killer whip attack:
  if (this->shoot_cooldown > 0) {
    this->shoot_cooldown--;
  }

  if (this->level_data.platformer && this->level_data.player.num_frames >= 7) {
    if (!this->is_attacking &&
        ((this->frame_keys_pressed & KEY_Y) ||
         controller_manager->is_action_activated("Shoot") ||
         (keys & KEY_Y))) {
      this->start_whip_attack();
    }
  } else if (controller_manager->is_action_activated("Shoot") || (keys & (KEY_Y))) {
    if (this->shoot_cooldown == 0) {
      this->shoot_bullet();
      this->shoot_cooldown = 12;  // Rate limit between shots (~5 shots/sec).
    }
  }
}

void LevelScene::shoot_bullet(void) {
  if (this->free_bullet_slots.empty()) {
    return;
  }

  if (!this->player.has_component<TransformComponent>()) {
    return;
  }

  Game* game = Game::get_instance();
  Registry* registry = game->get_registry();
  AssetManager* asset_manager = game->get_asset_manager();

  u8 slot = this->free_bullet_slots.back();
  this->free_bullet_slots.pop_back();

  const auto& player_transform = this->player.get_component<TransformComponent>();

  u16 bullet_gfx_id = asset_manager->get_gfx_id("Player_Bullet");
  u16 bullet_pal_id = asset_manager->get_pal_id("Player_Bullet");

  s16 bullet_start_x = player_transform.position.x + 34;
  s16 bullet_start_y = player_transform.position.y + (this->player_height - 49);
  s32 bullet_vx = 240;
  s32 bullet_vy = 0;

  if (this->level_data.platformer) {
    bullet_start_x = (this->player_dir_x >= 0)
                         ? (player_transform.position.x + this->player_width)
                         : (player_transform.position.x - BULLET_WIDTH);
    bullet_start_y = player_transform.position.y + (this->player_height / 3);
    bullet_vx = (this->player_dir_x >= 0) ? 240 : -240;
    bullet_vy = 0;
  } else if (this->level_data.free_roam) {
    bullet_start_x = player_transform.position.x + (this->player_width / 2) - (BULLET_WIDTH / 2) + (this->player_dir_x * 20);
    bullet_start_y = player_transform.position.y + (this->player_height / 2) - (BULLET_HEIGHT / 2) + (this->player_dir_y * 20);
    bullet_vx = this->player_dir_x * 240;
    bullet_vy = this->player_dir_y * 240;
  }

  s16 screen_x = static_cast<s16>(bullet_start_x - this->camera_x);
  s16 screen_y = static_cast<s16>(bullet_start_y - this->camera_y);

  NF_Create3dSprite(slot, bullet_gfx_id, bullet_pal_id, screen_x, screen_y);

  Entity bullet = registry->create_entity();
  bullet.add_component<TransformComponent>(Vec2f(bullet_start_x, bullet_start_y));
  bullet.add_component<RigidBodyComponent>(Vec2f(bullet_vx, bullet_vy));
  bullet.add_component<SpriteComponent>(
    0,               // Screen (0 = Top Screen).
    slot,            // 3D Sprite hardware slot ID.
    bullet_gfx_id,   // Loaded GFX RAM/VRAM slot.
    bullet_pal_id,   // Loaded Palette RAM/VRAM slot.
    BULLET_WIDTH,    // Width (8).
    BULLET_HEIGHT,   // Height (8).
    true,            // is_3D.
    false            // is_rotscale.
  );

  bullet.add_component<AnimationComponent>(
    2,               // 2 frames.
    8,               // Switch frame every 8 frames.
    true             // Loop animation.
  );

  bullet.add_component<CircleColliderComponent>(4, BULLET_WIDTH, BULLET_HEIGHT);
  bullet.add_component<ProjectileComponent>(20, true);

  this->active_bullets.push_back(bullet);
}

void LevelScene::update_bullets(void) {
  Registry* registry = Game::get_instance()->get_registry();

  s32 min_x = this->camera_x - 16;
  s32 max_x = this->camera_x + static_cast<s32>(SCREEN_WIDTH) + 16;
  s32 min_y = this->camera_y - 16;
  s32 max_y = this->camera_y + static_cast<s32>(SCREEN_HEIGHT) + 16;

  if (this->current_room != nullptr) {
    min_x = std::max<s32>(min_x, ROOM_WALL_THICKNESS);
    max_x = std::min<s32>(max_x, this->active_world_width - ROOM_WALL_THICKNESS - BULLET_WIDTH);
    min_y = std::max<s32>(min_y, ROOM_CEILING_THICKNESS);
  }

  for (auto it = this->active_bullets.begin(); it != this->active_bullets.end(); ) {
    Entity bullet = *it;

    // Check if bullet was destroyed by DamageSystem upon collision:
    if (registry->is_entity_to_remove(bullet) || !bullet.has_component<TransformComponent>()) {
      if (bullet.has_component<SpriteComponent>()) {
        auto& sprite = bullet.get_component<SpriteComponent>();
        u8 slot = sprite.id;

        if (slot < NF_3DSPRITES && NF_3DSPRITE[slot].inuse) {
          NF_Delete3dSprite(slot);
        }

        bullet.remove_component<SpriteComponent>();
        this->free_bullet_slots.push_back(slot);
      }

      it = this->active_bullets.erase(it);
      continue;
    }

    auto& transform = bullet.get_component<TransformComponent>();

    // Check if bullet hit the room's enclosing walls or traveled outside camera bounds:
    if (transform.position.x > max_x || transform.position.x < min_x ||
        transform.position.y > max_y || transform.position.y < min_y) {

      if (bullet.has_component<SpriteComponent>()) {
        auto& sprite = bullet.get_component<SpriteComponent>();
        u8 slot = sprite.id;

        if (slot < NF_3DSPRITES && NF_3DSPRITE[slot].inuse) {
          NF_Delete3dSprite(slot);
        }

        bullet.remove_component<SpriteComponent>();
        this->free_bullet_slots.push_back(slot);
      }

      bullet.delete_entity();
      it = this->active_bullets.erase(it);
      continue;
    }

    ++it;
  }
}

void LevelScene::spawn_enemy_from_config(const EnemySpawnConfig& cfg) {
  const auto& spawner = this->get_active_spawner();
  size_t max_enemies = spawner.enabled ? spawner.max_active : 10;

  if (this->free_menace_slots.empty() || this->active_menaces.size() >= max_enemies) {
    return;
  }

  Game* game = Game::get_instance();
  Registry* registry = game->get_registry();
  AssetManager* asset_manager = game->get_asset_manager();

  u16 gfx_id = asset_manager->get_gfx_id(cfg.sprite_id);
  u16 pal_id = asset_manager->get_pal_id(cfg.sprite_id);
  if (gfx_id == 255 || pal_id == 255) {
    return;
  }

  u8 slot = this->free_menace_slots.back();
  this->free_menace_slots.pop_back();

  s16 spawn_x = cfg.x;
  s16 spawn_y = cfg.y;
  if (cfg.is_boss) {
    s32 left_lim = (this->current_room != nullptr) ? ROOM_WALL_THICKNESS : 8;
    s32 right_lim = (this->current_room != nullptr)
                        ? (this->active_world_width - ROOM_WALL_THICKNESS - cfg.width)
                        : (this->active_world_width - cfg.width - 8);
    spawn_x = static_cast<s16>((left_lim + right_lim) / 2);
  }

  NF_Create3dSprite(slot, gfx_id, pal_id, spawn_x - this->camera_x, spawn_y - this->camera_y);
  if (cfg.is_boss) {
    if (cfg.width < 64) {
      NF_Scale3dSprite(slot, 96, 96);
    }
    this->room_has_boss = true;
    this->boss_max_hp = cfg.hp;
  }

  Entity new_enemy = registry->create_entity();
  new_enemy.add_component<TransformComponent>(Vec2f(spawn_x, spawn_y));
  new_enemy.add_component<RigidBodyComponent>(Vec2f(cfg.is_boss ? 0 : -cfg.speed, 0));
  new_enemy.add_component<SpriteComponent>(
    0, slot, gfx_id, pal_id, cfg.width, cfg.height, true, false
  );

  if (cfg.num_frames > 1) {
    new_enemy.add_component<AnimationComponent>(
      cfg.num_frames, cfg.anim_speed, true, 0, cfg.is_boss
    );
  }

  new_enemy.add_component<CircleColliderComponent>(cfg.collider_radius, cfg.width, cfg.height);
  new_enemy.add_component<HealthComponent>(cfg.hp, cfg.hp);
  new_enemy.add_component<EnemyComponent>(cfg.speed, cfg.homing, cfg.is_boss);

  this->active_menaces.push_back(new_enemy);
  NF_Sort3dSprites();
}

void LevelScene::spawn_random_menace(void) {
  const auto& spawner = this->get_active_spawner();
  if (!spawner.enabled) {
    return;
  }

  s16 max_y = SCREEN_HEIGHT - MENACE_HEIGHT;
  if (this->level_data.platformer) {
    max_y = 140;
  }

  s32 speed_range = (spawner.max_speed > spawner.min_speed)
                        ? (spawner.max_speed - spawner.min_speed + 1)
                        : 1;

  EnemySpawnConfig cfg;
  cfg.sprite_id = spawner.sprite_id;
  cfg.x = static_cast<s16>(this->camera_x + SCREEN_WIDTH);
  cfg.y = static_cast<s16>(this->camera_y + (rand() % (max_y + 1)));
  cfg.width = MENACE_WIDTH;
  cfg.height = MENACE_HEIGHT;
  cfg.num_frames = 4;
  cfg.anim_speed = 30;
  cfg.collider_radius = 16;
  cfg.speed = spawner.min_speed + (rand() % speed_range);
  cfg.hp = spawner.hp;
  cfg.homing = true;
  cfg.is_boss = false;

  this->spawn_enemy_from_config(cfg);
}

void LevelScene::update_menaces(void) {
  Registry* registry = Game::get_instance()->get_registry();
  const auto& spawner = this->get_active_spawner();

  // Continuous random spawner countdown (if enabled in level/room):
  if (spawner.enabled) {
    if (this->menace_spawn_timer > 0) {
      this->menace_spawn_timer--;
    } else {
      this->spawn_random_menace();
      u16 range = (spawner.max_interval > spawner.min_interval)
                      ? (spawner.max_interval - spawner.min_interval)
                      : 1;
      this->menace_spawn_timer = spawner.min_interval + (rand() % range);
    }
  }

  // Get player center position for homing/tracking:
  Vec2f player_center(0, 0);
  bool has_player = this->player.has_component<TransformComponent>();

  if (has_player) {
    const auto& pt = this->player.get_component<TransformComponent>();
    player_center.x = pt.position.x + (this->player_width / 2);
    player_center.y = pt.position.y + (this->player_height / 2);
  }

  s32 max_w = this->active_world_width;
  s32 max_h = this->active_world_height;

  for (auto it = this->active_menaces.begin(); it != this->active_menaces.end(); ) {
    Entity menace_entity = *it;

    // Check if Menace was destroyed by DamageSystem upon collision:
    if (registry->is_entity_to_remove(menace_entity) || !menace_entity.has_component<TransformComponent>()) {
      if (menace_entity.has_component<SpriteComponent>()) {
        auto& sprite = menace_entity.get_component<SpriteComponent>();
        u8 slot = sprite.id;

        if (slot < NF_3DSPRITES && NF_3DSPRITE[slot].inuse) {
          NF_Scale3dSprite(slot, 64, 64);
          NF_Delete3dSprite(slot);
        }

        menace_entity.remove_component<SpriteComponent>();
        this->free_menace_slots.push_back(slot);
      }

      this->menaces_defeated_count++;
      it = this->active_menaces.erase(it);
      continue;
    }

    // Check if Menace is playing its damage/death blinking animation:
    if (menace_entity.has_component<EnemyComponent>()) {
      auto& enemy_comp = menace_entity.get_component<EnemyComponent>();
      if (enemy_comp.dying_timer > 0) {
        if (menace_entity.has_component<RigidBodyComponent>()) {
          auto& rb = menace_entity.get_component<RigidBodyComponent>();
          rb.velocity.x = 0;
          rb.velocity.y = 0;
        }
        enemy_comp.dying_timer--;
        if (menace_entity.has_component<SpriteComponent>()) {
          u8 slot = menace_entity.get_component<SpriteComponent>().id;
          if (slot < NF_3DSPRITES && NF_3DSPRITE[slot].inuse) {
            NF_Show3dSprite(slot, (enemy_comp.dying_timer % 4) < 2);
          }
        }
        if (enemy_comp.dying_timer == 0) {
          if (menace_entity.has_component<SpriteComponent>()) {
            u8 slot = menace_entity.get_component<SpriteComponent>().id;
            if (slot < NF_3DSPRITES && NF_3DSPRITE[slot].inuse) {
              NF_Show3dSprite(slot, true);
              NF_Scale3dSprite(slot, 64, 64);
              NF_Delete3dSprite(slot);
            }
            menace_entity.remove_component<SpriteComponent>();
            this->free_menace_slots.push_back(slot);
          }
          menace_entity.delete_entity();
          this->menaces_defeated_count++;
          it = this->active_menaces.erase(it);
        } else {
          ++it;
        }
        continue;
      }
    }

    auto& transform = menace_entity.get_component<TransformComponent>();
    s32 ew = MENACE_WIDTH;
    s32 eh = MENACE_HEIGHT;
    u8 enemy_slot = 255;
    if (menace_entity.has_component<SpriteComponent>()) {
      const auto& sc = menace_entity.get_component<SpriteComponent>();
      ew = sc.width;
      eh = sc.height;
      enemy_slot = sc.id;
    }

    // Check if Menace traveled outside room/world limits:
    if (transform.position.x < -ew ||
        transform.position.x > max_w + 64 ||
        transform.position.y < -eh ||
        transform.position.y > max_h + 32) {

      if (menace_entity.has_component<SpriteComponent>()) {
        auto& sprite = menace_entity.get_component<SpriteComponent>();
        u8 slot = sprite.id;

        if (slot < NF_3DSPRITES && NF_3DSPRITE[slot].inuse) {
          NF_Scale3dSprite(slot, 64, 64);
          NF_Delete3dSprite(slot);
        }

        menace_entity.remove_component<SpriteComponent>();
        this->free_menace_slots.push_back(slot);
      }

      menace_entity.delete_entity();
      it = this->active_menaces.erase(it);
      continue;
    }

    // Update enemy / Boss movement:
    if (menace_entity.has_component<RigidBodyComponent>() && menace_entity.has_component<EnemyComponent>()) {
      auto& enemy = menace_entity.get_component<EnemyComponent>();
      auto& rb = menace_entity.get_component<RigidBodyComponent>();

      if (enemy.is_boss) {
        // Boss (Death) floating movement pattern within room limits:
        // Phase 0: Center -> Left
        // Phase 1: Left -> Right
        // Phase 2: Semi-circle from Right -> Left
        // Phase 3: Left -> Center (and repeat)
        rb.velocity.x = 0;
        rb.velocity.y = 0;

        s32 bw = ew;
        s32 bh = eh;

        s32 min_x = (this->current_room != nullptr) ? ROOM_WALL_THICKNESS : 8;
        s32 max_x = (this->current_room != nullptr)
                        ? (max_w - ROOM_WALL_THICKNESS - bw)
                        : (max_w - bw - 8);
        if (max_x < min_x) {
          max_x = min_x;
        }
        s32 center_x = (min_x + max_x) / 2;

        s32 min_y = (this->current_room != nullptr) ? (ROOM_CEILING_THICKNESS + 4) : 16;
        s32 max_y = std::max<s32>(min_y + 16, this->active_ground_y - bh - 4);
        s32 base_y = std::clamp<s32>(36, min_y, max_y);

        s32 step_px = std::clamp<s32>(enemy.speed, 1, 2);
        s32 float_bob = (sinLerp(static_cast<s16>((global_frame_counter * 256) & 0x7FFF)) * 5) >> 12;

        if (enemy.boss_phase == 0) {
          // Move from Center to Left:
          transform.position.x -= step_px;
          transform.position.y = base_y + float_bob;
          if (transform.position.x <= min_x) {
            transform.position.x = min_x;
            enemy.boss_phase = 1;
          }
        } else if (enemy.boss_phase == 1) {
          // Move from Left to Right:
          transform.position.x += step_px;
          transform.position.y = base_y + float_bob;
          if (transform.position.x >= max_x) {
            transform.position.x = max_x;
            enemy.boss_phase = 2;
            enemy.boss_angle = 0;
          }
        } else if (enemy.boss_phase == 2) {
          // Move in a semi-circle from Right (angle=0) to Left (angle=16384 = pi):
          s32 rx = (max_x - min_x) / 2;
          s32 ry = std::max<s32>(16, max_y - base_y);
          enemy.boss_angle += 96 * step_px;

          if (enemy.boss_angle >= 16384) {
            transform.position.x = min_x;
            transform.position.y = base_y;
            enemy.boss_phase = 3;
            enemy.boss_angle = 0;
          } else {
            s16 ang = static_cast<s16>(enemy.boss_angle);
            transform.position.x = center_x + ((rx * cosLerp(ang)) >> 12);
            transform.position.y = base_y + ((ry * sinLerp(ang)) >> 12);
          }
        } else {
          // Phase 3: Move from Left back to Center, then restart at Phase 0:
          transform.position.x += step_px;
          transform.position.y = base_y + float_bob;
          if (transform.position.x >= center_x) {
            transform.position.x = center_x;
            enemy.boss_phase = 0;
          }
        }

        transform.position.x = std::clamp<s32>(transform.position.x, min_x, max_x);
        transform.position.y = std::clamp<s32>(transform.position.y, min_y, max_y);
      } else if (has_player && enemy.homing && this->level_data.platformer) {
        // Grounded platformer walker (e.g. Disc_Armor): walks slowly towards the player along the floor:
        rb.velocity.x = 0;
        rb.velocity.y = 0;

        s32 enemy_cx = transform.position.x + (ew / 2);
        s32 dx = player_center.x - enemy_cx;

        // Walk slowly horizontally towards the player (1 px every 2 frames when speed <= 35, else 1 px/frame):
        bool should_step = (enemy.speed >= 45) || ((global_frame_counter % 2) == 0);
        if (should_step && std::abs(dx) > 2) {
          s32 dir = (dx > 0) ? 1 : -1;
          transform.position.x += dir;

          if (enemy_slot < NF_3DSPRITES && NF_3DSPRITE[enemy_slot].inuse) {
            NF_Rotate3dSprite(enemy_slot, 0, (dir > 0) ? 256 : 0, 0);
          }
        }

        s32 min_x = (this->current_room != nullptr) ? ROOM_WALL_THICKNESS : 0;
        s32 max_x = (this->current_room != nullptr)
                        ? (max_w - ROOM_WALL_THICKNESS - ew)
                        : (max_w - ew);
        if (max_x >= min_x) {
          transform.position.x = std::clamp<s32>(transform.position.x, min_x, max_x);
        }
      } else if (has_player && enemy.homing) {
        s32 menace_cx = transform.position.x + (ew / 2);
        s32 menace_cy = transform.position.y + (eh / 2);

        s32 dx = player_center.x - menace_cx;
        s32 dy = player_center.y - menace_cy;

        u32 dist_sq = (dx * dx) + (dy * dy);
        u32 dist = sqrt32(dist_sq);

        if (dist > 0) {
          rb.velocity.x = (dx * enemy.speed) / static_cast<s32>(dist);
          rb.velocity.y = (dy * enemy.speed) / static_cast<s32>(dist);
        }
      } else {
        // Patrol back and forth horizontally between the room's stone walls:
        s32 left_bound = (this->current_room != nullptr) ? ROOM_WALL_THICKNESS + 4 : 8;
        s32 right_bound = (this->current_room != nullptr) ? (max_w - ROOM_WALL_THICKNESS - 4) : (max_w - 8);

        if (transform.position.x <= left_bound && rb.velocity.x < 0) {
          rb.velocity.x = enemy.speed;
        } else if (transform.position.x + ew >= right_bound && rb.velocity.x > 0) {
          rb.velocity.x = -enemy.speed;
        }
      }
    }

    ++it;
  }
}

void LevelScene::update_ui(void) {
  if (this->last_update_tick != 0 && (global_frame_counter - this->last_update_tick < 5)) {
    return;
  }

  this->last_update_tick = global_frame_counter;

  s32 px = 0;
  s32 py = 0;
  if (this->player.has_component<TransformComponent>()) {
    const auto& pt = this->player.get_component<TransformComponent>();
    px = pt.position.x;
    py = pt.position.y;
  }

  printf("\x1b[1;2H==============================");
  printf("\x1b[2;2H %-28.28s ", this->level_data.name.c_str());
  printf("\x1b[3;2H==============================");

  if (this->current_room != nullptr) {
    printf("\x1b[4;2HRoom[%d]: %-20.20s",
           this->current_room->id, this->current_room->name.c_str());
    printf("\x1b[5;2HSize: %ux%u (%ldx%ld px)        ",
           this->current_room->screens_w, this->current_room->screens_h,
           static_cast<long>(this->active_world_width),
           static_cast<long>(this->active_world_height));

    // Show available room exits for backtracking/exploration:
    bool has_l = false, has_r = false, has_u = false, has_d = false;
    for (const auto& c : this->current_room->connections) {
      if (c.side == ExitSide::LEFT) has_l = true;
      if (c.side == ExitSide::RIGHT) has_r = true;
      if (c.side == ExitSide::TOP) has_u = true;
      if (c.side == ExitSide::BOTTOM) has_d = true;
    }
    printf("\x1b[6;2HDoors: %s%s%s%s                ",
           has_l ? "[LEFT] " : "",
           has_r ? "[RIGHT] " : "",
           has_u ? "[TOP] " : "",
           has_d ? "[BOTTOM]" : "");

    printf("\x1b[8;2HControls: D-Pad:Move B/A:Jump ");
    printf("\x1b[9;2H          Y:Attack START:Pause");
    printf("\x1b[10;2H------------------------------");
    printf("\x1b[11;2HHugh Lives : %2d | Ground:%s  ",
           this->player_lives, this->is_grounded ? "YES" : "AIR");
    printf("\x1b[12;2HHugh Pos   : (%4ld, %4ld)     ", static_cast<long>(px), static_cast<long>(py));
    printf("\x1b[13;2HRoom Enemy : %2d | Total:%3lu  ",
           static_cast<int>(this->active_menaces.size()),
           this->menaces_defeated_count);

    if (this->current_room->is_boss_room) {
      int boss_hp = 0;
      for (const auto& enemy : this->active_menaces) {
        if (enemy.is_alive() && enemy.has_component<EnemyComponent>() &&
            enemy.get_component<EnemyComponent>().is_boss &&
            enemy.has_component<HealthComponent>()) {
          boss_hp = enemy.get_component<HealthComponent>().health;
          break;
        }
      }
      printf("\x1b[15;2H*** BOSS: %3d / %3d HP ***    ", boss_hp, this->boss_max_hp);
    } else {
      printf("\x1b[15;2H                              ");
    }
  } else {
    printf("\x1b[5;2HControls:");
    printf("\x1b[6;4H- D-Pad : Move Player      ");
    printf("\x1b[7;4H- Y     : Shoot            ");
    printf("\x1b[8;4H- START : Pause / Resume   ");
    printf("\x1b[9;4H- L + R : Return to Menu   ");
    printf("\x1b[10;4H- SELECT: Shutdown Console ");
    printf("\x1b[11;2H------------------------------");

    if (this->level_data.free_roam) {
      printf("\x1b[12;2HPlayer Pos : (%4ld, %4ld)     ", static_cast<long>(px), static_cast<long>(py));
      printf("\x1b[13;2HCamera Pos : (%4ld, %4ld)     ", static_cast<long>(this->camera_x), static_cast<long>(this->camera_y));
      printf("\x1b[14;2HWorld Limit: %4ld x %4ld      ",
             static_cast<long>(this->active_world_width),
             static_cast<long>(this->active_world_height));
      printf("\x1b[15;2HWorld Props: %2d               ", static_cast<int>(this->active_props.size()));
    } else {
      printf("\x1b[12;2HPlayer Lives   : %2d           ", this->player_lives);
      printf("\x1b[13;2HActive Menaces : %2d / %2d      ",
             static_cast<int>(this->active_menaces.size()),
             static_cast<int>(this->level_data.spawner.max_active));
      if (this->level_data.target_score > 0) {
        printf("\x1b[14;2HDefeated Goal  : %2lu / %2lu      ",
               this->menaces_defeated_count,
               this->level_data.target_score);
        printf("\x1b[15;2HActive Props   : %2d            ", static_cast<int>(this->active_props.size()));
      } else {
        printf("\x1b[14;2HDefeated Score : %4lu         ", this->menaces_defeated_count);
        printf("\x1b[15;2HActive Bullets : %2d           ", static_cast<int>(this->active_bullets.size()));
      }
    }
  }

  if (this->is_paused) {
    printf("\x1b[17;4H***PAUSED (START/B:Title)***");
    printf("\x1b[18;4HPress START to resume       ");
  } else {
    printf("\x1b[17;2H                              ");
    printf("\x1b[18;2H                              ");
  }
}
