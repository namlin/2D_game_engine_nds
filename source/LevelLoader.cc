#include "../include/LevelLoader.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

static FILE* open_level_file(const std::string& path, const char* mode) {
  FILE* f = fopen(path.c_str(), mode);
  if (f != nullptr) {
    return f;
  }

  std::string nitro_path = "nitro:/" + path;
  f = fopen(nitro_path.c_str(), mode);
  if (f != nullptr) {
    return f;
  }

  std::string slash_path = "/" + path;
  return fopen(slash_path.c_str(), mode);
}

static ExitSide parse_exit_side(const char* side_str) {
  if (strcmp(side_str, "LEFT") == 0) {
    return ExitSide::LEFT;
  }
  if (strcmp(side_str, "TOP") == 0) {
    return ExitSide::TOP;
  }
  if (strcmp(side_str, "BOTTOM") == 0) {
    return ExitSide::BOTTOM;
  }
  return ExitSide::RIGHT;
}

static const char* exit_side_to_str(ExitSide side) {
  switch (side) {
    case ExitSide::LEFT:
      return "LEFT";
    case ExitSide::RIGHT:
      return "RIGHT";
    case ExitSide::TOP:
      return "TOP";
    case ExitSide::BOTTOM:
      return "BOTTOM";
  }
  return "RIGHT";
}

bool LevelLoader::load_from_file(const std::string& file_path, LevelData& out_data) {
  FILE* file = open_level_file(file_path, "r");
  if (file == nullptr) {
    return false;
  }

  out_data = LevelData();
  out_data.spawner.enabled = false;

  RoomData* current_room = nullptr;

  char line[256];
  while (fgets(line, sizeof(line), file) != nullptr) {
    // Strip trailing newline/carriage return:
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r' || line[len - 1] == ' ')) {
      line[--len] = '\0';
    }

    // Skip leading whitespace:
    char* ptr = line;
    while (*ptr == ' ' || *ptr == '\t') {
      ptr++;
    }

    // Skip empty lines and comments:
    if (*ptr == '\0' || *ptr == '#') {
      continue;
    }

    char cmd[32] = {};
    if (sscanf(ptr, "%31s", cmd) != 1) {
      continue;
    }

    if (strcmp(cmd, "NAME") == 0) {
      const char* name_start = ptr + 4;
      while (*name_start == ' ' || *name_start == '\t') {
        name_start++;
      }
      out_data.name = name_start;
    }

    else if (strcmp(cmd, "NEXT_SCENE") == 0) {
      char next_buf[64] = {};
      if (sscanf(ptr, "%*s %63s", next_buf) == 1) {
        out_data.next_scene = next_buf;
      }
    }

    else if (strcmp(cmd, "TARGET_SCORE") == 0) {
      unsigned int target = 0;
      if (sscanf(ptr, "%*s %u", &target) == 1) {
        out_data.target_score = static_cast<u32>(target);
      }
    }

    else if (strcmp(cmd, "WORLD") == 0) {
      // WORLD <width> <height> <free_roam>
      int w = 256, h = 192, free_roam_int = 0;
      if (sscanf(ptr, "%*s %d %d %d", &w, &h, &free_roam_int) >= 2) {
        out_data.world_width = w;
        out_data.world_height = h;
        out_data.free_roam = (free_roam_int != 0);
      }
    }

    else if (strcmp(cmd, "PLATFORMER") == 0) {
      // PLATFORMER <gravity_subpx> <jump_vel_subpx> <ground_y>
      int grav = 12, jump_v = -270, ground = 176;
      if (sscanf(ptr, "%*s %d %d %d", &grav, &jump_v, &ground) >= 3) {
        out_data.platformer = true;
        out_data.free_roam = true;
        out_data.gravity = grav;
        out_data.jump_velocity = jump_v;
        out_data.ground_y = ground;
      }
    }

    else if (strcmp(cmd, "RENDER_BOUNDS") == 0) {
      // RENDER_BOUNDS <0|1|false|true>
      char val_buf[16] = {};
      if (sscanf(ptr, "%*s %15s", val_buf) == 1) {
        bool flag = (strcmp(val_buf, "1") == 0 ||
                     strcmp(val_buf, "true") == 0 ||
                     strcmp(val_buf, "TRUE") == 0);
        if (current_room != nullptr) {
          current_room->render_bounds_override = flag ? 1 : 0;
        } else {
          out_data.render_bounds = flag;
        }
      }
    }

    else if (strcmp(cmd, "BGM") == 0) {
      char path_buf[128] = {};
      unsigned int rate = 22050;
      int loop_int = 1;
      if (sscanf(ptr, "%*s %127s %u %d", path_buf, &rate, &loop_int) >= 1) {
        out_data.bgm.file_path = path_buf;
        out_data.bgm.sample_rate = rate;
        out_data.bgm.loop = (loop_int != 0);
      }
    }

    else if (strcmp(cmd, "BG") == 0) {
      // BG <layer> <bg_id> <file_path> <width> <height> <priority> <scroll_speed_x> <stream_total_width> [scroll_speed_y]
      unsigned int layer = 3, width = 256, height = 256, prio = 3;
      int scroll_speed_x = 0, param8 = 0, param9 = 0;
      char id_buf[64] = {};
      char path_buf[128] = {};
      int matched = sscanf(ptr, "%*s %u %63s %127s %u %u %u %d %d %d",
                           &layer, id_buf, path_buf, &width, &height, &prio,
                           &scroll_speed_x, &param8, &param9);
      if (matched >= 7) {
        BgLayerConfig bg;
        bg.layer = static_cast<u8>(layer);
        bg.bg_id = id_buf;
        bg.file_path = path_buf;
        bg.width = static_cast<u16>(width);
        bg.height = static_cast<u16>(height);
        bg.priority = static_cast<u8>(prio);
        bg.scroll_speed_x = scroll_speed_x;
        if (matched == 8) {
          // If 8th value is < 256, user omitted stream_total_width and passed scroll_speed_y:
          if (param8 >= 256) {
            bg.stream_total_width = param8;
            bg.scroll_speed_y = 0;
          } else {
            bg.stream_total_width = 0;
            bg.scroll_speed_y = param8;
          }
        } else if (matched >= 9) {
          bg.stream_total_width = (param8 >= 256) ? param8 : 0;
          bg.scroll_speed_y = param9;
        }
        if (current_room != nullptr) {
          current_room->backgrounds.push_back(bg);
        } else {
          out_data.backgrounds.push_back(bg);
        }
      }
    }

    else if (strcmp(cmd, "ASSET") == 0) {
      // ASSET <sprite_id> <file_path> <width> <height> <gfx_slot> <pal_slot> [keepframes]
      char id_buf[64] = {};
      char path_buf[128] = {};
      unsigned int w = 32, h = 32, gfx = 0, pal = 0;
      int keep = 0;
      int matched = sscanf(ptr, "%*s %63s %127s %u %u %u %u %d",
                           id_buf, path_buf, &w, &h, &gfx, &pal, &keep);
      if (matched >= 6) {
        SpriteAssetConfig asset;
        asset.sprite_id = id_buf;
        asset.file_path = path_buf;
        asset.width = static_cast<u16>(w);
        asset.height = static_cast<u16>(h);
        asset.gfx_slot = static_cast<u16>(gfx);
        asset.pal_slot = static_cast<u16>(pal);
        asset.keepframes = (keep != 0);
        out_data.sprite_assets.push_back(asset);
      }
    }

    else if (strcmp(cmd, "PLAYER") == 0) {
      // PLAYER <sprite_id> <start_x> <start_y> <speed> <lives> [width] [height] [num_frames] [collider_radius] [start_room_id]
      char id_buf[64] = {};
      int x = 20, y = 64, speed = 2, lives = 1, start_room = 0;
      unsigned int w = 64, h = 64, frames = 2, radius = 16;
      int matched = sscanf(ptr, "%*s %63s %d %d %d %d %u %u %u %u %d",
                           id_buf, &x, &y, &speed, &lives, &w, &h, &frames, &radius, &start_room);
      if (matched >= 3) {
        out_data.player.sprite_id = id_buf;
        out_data.player.start_x = static_cast<s16>(x);
        out_data.player.start_y = static_cast<s16>(y);
        out_data.player.speed = static_cast<s16>(speed);
        out_data.player.lives = lives;
        if (matched >= 7) {
          out_data.player.width = static_cast<u16>(w);
          out_data.player.height = static_cast<u16>(h);
        }
        if (matched >= 8) {
          out_data.player.num_frames = static_cast<u8>(frames);
        }
        if (matched >= 9) {
          out_data.player.collider_radius = static_cast<u16>(radius);
        }
        if (matched >= 10) {
          out_data.player.start_room_id = start_room;
        }
      }
    }

    else if (strcmp(cmd, "ROOM") == 0) {
      // ROOM <id> <screens_w> <screens_h> <ground_y> [name...]
      int id = 0, ground = 176, chars_read = 0;
      unsigned int sw = 1, sh = 1;
      if (sscanf(ptr, "%*s %d %u %u %d %n", &id, &sw, &sh, &ground, &chars_read) >= 4) {
        RoomData room;
        room.id = id;
        room.screens_w = static_cast<u8>(std::max(1u, sw));
        room.screens_h = static_cast<u8>(std::max(1u, sh));
        room.ground_y = ground;
        room.spawner.enabled = false;

        const char* rname = ptr + chars_read;
        while (*rname == ' ' || *rname == '\t') {
          rname++;
        }
        if (*rname != '\0') {
          room.name = rname;
        } else {
          char default_name[32];
          snprintf(default_name, sizeof(default_name), "ROOM %d", id);
          room.name = default_name;
        }

        out_data.rooms.push_back(room);
        current_room = &out_data.rooms.back();
      }
    }

    else if (strcmp(cmd, "ROOM_BOSS") == 0) {
      int is_boss = 1;
      if (sscanf(ptr, "%*s %d", &is_boss) >= 1 && current_room != nullptr) {
        current_room->is_boss_room = (is_boss != 0);
      }
    }

    else if (strcmp(cmd, "ROOM_BGM") == 0) {
      char path_buf[128] = {};
      unsigned int rate = 22050;
      int loop_int = 1;
      if (sscanf(ptr, "%*s %127s %u %d", path_buf, &rate, &loop_int) >= 1 && current_room != nullptr) {
        current_room->custom_bgm.file_path = path_buf;
        current_room->custom_bgm.sample_rate = rate;
        current_room->custom_bgm.loop = (loop_int != 0);
      }
    }

    else if (strcmp(cmd, "DOOR") == 0) {
      // DOOR <LEFT|RIGHT|TOP|BOTTOM> <span_min> <span_max> <target_room_id> <target_x> <target_y>
      char side_buf[16] = {};
      int smin = 0, smax = 192, target_id = 0, tx = 16, ty = 144;
      if (sscanf(ptr, "%*s %15s %d %d %d %d %d",
                 side_buf, &smin, &smax, &target_id, &tx, &ty) >= 6 &&
          current_room != nullptr) {
        RoomConnection conn;
        conn.side = parse_exit_side(side_buf);
        conn.span_min = static_cast<s16>(smin);
        conn.span_max = static_cast<s16>(smax);
        conn.target_room_id = target_id;
        conn.target_x = static_cast<s16>(tx);
        conn.target_y = static_cast<s16>(ty);
        current_room->connections.push_back(conn);
      }
    }

    else if (strcmp(cmd, "PLATFORM") == 0 || strcmp(cmd, "WALL") == 0) {
      // PLATFORM/WALL <sprite_id> <x> <y> <width> <height>
      char id_buf[64] = {};
      int x = 0, y = 0;
      unsigned int w = 32, h = 16;
      if (sscanf(ptr, "%*s %63s %d %d %u %u", id_buf, &x, &y, &w, &h) >= 5) {
        PlatformConfig plat;
        plat.sprite_id = id_buf;
        plat.x = static_cast<s16>(x);
        plat.y = static_cast<s16>(y);
        plat.width = static_cast<u16>(w);
        plat.height = static_cast<u16>(h);
        plat.is_solid_wall = (strcmp(cmd, "WALL") == 0);
        if (current_room != nullptr) {
          current_room->platforms.push_back(plat);
        } else {
          out_data.platforms.push_back(plat);
        }
      }
    }

    else if (strcmp(cmd, "PROP") == 0) {
      // PROP <trigger_dist> <sprite_id> <x> <y> <w> <h> <radius> <vx> <vy> <hp>
      int trigger = 0, x = 0, y = 0, vx = -60, vy = 0, hp = 0;
      unsigned int w = 32, h = 32, radius = 16;
      char id_buf[64] = {};
      if (sscanf(ptr, "%*s %d %63s %d %d %u %u %u %d %d %d",
                 &trigger, id_buf, &x, &y, &w, &h, &radius, &vx, &vy, &hp) >= 7) {
        PropSpawnConfig prop;
        prop.trigger_distance = trigger;
        prop.sprite_id = id_buf;
        prop.x = static_cast<s16>(x);
        prop.y = static_cast<s16>(y);
        prop.width = static_cast<u16>(w);
        prop.height = static_cast<u16>(h);
        prop.collider_radius = static_cast<u16>(radius);
        prop.velocity_x = vx;
        prop.velocity_y = vy;
        prop.hp = hp;
        if (current_room != nullptr) {
          current_room->props.push_back(prop);
        } else {
          out_data.props.push_back(prop);
        }
      }
    }

    else if (strcmp(cmd, "ENEMY") == 0 || strcmp(cmd, "BOSS") == 0) {
      // ENEMY/BOSS <trigger_dist> <sprite_id> <x> <y> <w> <h> <frames> <anim_speed> <radius> <speed> <hp> <homing>
      int trigger = 0, x = 256, y = 80, speed = 50, hp = 40, homing = 1;
      unsigned int w = 32, h = 32, frames = 4, anim_spd = 30, radius = 16;
      char id_buf[64] = {};
      if (sscanf(ptr, "%*s %d %63s %d %d %u %u %u %u %u %d %d %d",
                 &trigger, id_buf, &x, &y, &w, &h, &frames, &anim_spd, &radius, &speed, &hp, &homing) >= 11) {
        EnemySpawnConfig enemy;
        enemy.trigger_distance = trigger;
        enemy.sprite_id = id_buf;
        enemy.x = static_cast<s16>(x);
        enemy.y = static_cast<s16>(y);
        enemy.width = static_cast<u16>(w);
        enemy.height = static_cast<u16>(h);
        enemy.num_frames = static_cast<u8>(frames);
        enemy.anim_speed = static_cast<u8>(anim_spd);
        enemy.collider_radius = static_cast<u16>(radius);
        enemy.speed = speed;
        enemy.hp = hp;
        enemy.homing = (homing != 0);
        enemy.is_boss = (strcmp(cmd, "BOSS") == 0);
        if (current_room != nullptr) {
          current_room->enemies.push_back(enemy);
        } else {
          out_data.enemies.push_back(enemy);
        }
      }
    }

    else if (strcmp(cmd, "SPAWNER") == 0) {
      // SPAWNER <sprite_id> <min_interval> <max_interval> <max_active> <min_speed> <max_speed> <hp>
      char id_buf[64] = {};
      unsigned int min_int = 45, max_int = 90, max_act = 6;
      int min_spd = 35, max_spd = 75, hp = 40;
      if (sscanf(ptr, "%*s %63s %u %u %u %d %d %d",
                 id_buf, &min_int, &max_int, &max_act, &min_spd, &max_spd, &hp) >= 7) {
        RandomSpawnerConfig spawner;
        spawner.enabled = true;
        spawner.sprite_id = id_buf;
        spawner.min_interval = static_cast<u16>(min_int);
        spawner.max_interval = static_cast<u16>(max_int);
        spawner.max_active = static_cast<u8>(max_act);
        spawner.min_speed = min_spd;
        spawner.max_speed = max_spd;
        spawner.hp = hp;
        if (current_room != nullptr) {
          current_room->spawner = spawner;
        } else {
          out_data.spawner = spawner;
        }
      }
    }
  }

  fclose(file);

  auto sort_props = [](std::vector<PropSpawnConfig>& vec) {
    std::sort(vec.begin(), vec.end(),
              [](const PropSpawnConfig& a, const PropSpawnConfig& b) {
                return a.trigger_distance < b.trigger_distance;
              });
  };
  auto sort_enemies = [](std::vector<EnemySpawnConfig>& vec) {
    std::sort(vec.begin(), vec.end(),
              [](const EnemySpawnConfig& a, const EnemySpawnConfig& b) {
                return a.trigger_distance < b.trigger_distance;
              });
  };

  sort_props(out_data.props);
  sort_enemies(out_data.enemies);
  for (auto& room : out_data.rooms) {
    sort_props(room.props);
    sort_enemies(room.enemies);
  }

  return true;
}

bool LevelLoader::save_to_file(const std::string& file_path, const LevelData& data) {
  FILE* file = fopen(file_path.c_str(), "w");
  if (file == nullptr) {
    return false;
  }

  fprintf(file, "# Level Definition File\n");
  fprintf(file, "NAME %s\n", data.name.c_str());
  fprintf(file, "NEXT_SCENE %s\n", data.next_scene.c_str());
  fprintf(file, "TARGET_SCORE %lu\n", static_cast<unsigned long>(data.target_score));
  fprintf(file, "WORLD %ld %ld %d\n",
          static_cast<long>(data.world_width),
          static_cast<long>(data.world_height),
          data.free_roam ? 1 : 0);

  if (data.platformer) {
    fprintf(file, "PLATFORMER %ld %ld %ld\n",
            static_cast<long>(data.gravity),
            static_cast<long>(data.jump_velocity),
            static_cast<long>(data.ground_y));
  }
  fprintf(file, "\n");

  if (!data.bgm.file_path.empty()) {
    fprintf(file, "BGM %s %lu %d\n\n",
            data.bgm.file_path.c_str(),
            static_cast<unsigned long>(data.bgm.sample_rate),
            data.bgm.loop ? 1 : 0);
  }

  fprintf(file, "# Backgrounds: BG <layer> <id> <path> <w> <h> <prio> <scroll_speed_x> <stream_w> <scroll_speed_y>\n");
  for (const auto& bg : data.backgrounds) {
    fprintf(file, "BG %u %s %s %u %u %u %ld %ld %ld\n",
            bg.layer, bg.bg_id.c_str(), bg.file_path.c_str(),
            bg.width, bg.height, bg.priority,
            static_cast<long>(bg.scroll_speed_x),
            static_cast<long>(bg.stream_total_width),
            static_cast<long>(bg.scroll_speed_y));
  }
  fprintf(file, "\n");

  fprintf(file, "# 3D Sprite Assets: ASSET <id> <path> <w> <h> <gfx_slot> <pal_slot> <keepframes>\n");
  for (const auto& asset : data.sprite_assets) {
    fprintf(file, "ASSET %s %s %u %u %u %u %d\n",
            asset.sprite_id.c_str(), asset.file_path.c_str(),
            asset.width, asset.height, asset.gfx_slot, asset.pal_slot,
            asset.keepframes ? 1 : 0);
  }
  fprintf(file, "\n");

  fprintf(file, "# Player: PLAYER <sprite_id> <start_x> <start_y> <speed> <lives> <w> <h> <frames> <radius> <start_room>\n");
  fprintf(file, "PLAYER %s %d %d %d %d %u %u %u %u %d\n\n",
          data.player.sprite_id.c_str(),
          data.player.start_x, data.player.start_y,
          data.player.speed, data.player.lives,
          data.player.width, data.player.height,
          data.player.num_frames, data.player.collider_radius,
          data.player.start_room_id);

  for (const auto& room : data.rooms) {
    fprintf(file, "ROOM %d %u %u %ld %s\n",
            room.id, room.screens_w, room.screens_h,
            static_cast<long>(room.ground_y), room.name.c_str());
    if (room.is_boss_room) {
      fprintf(file, "ROOM_BOSS 1\n");
    }
    if (!room.custom_bgm.file_path.empty()) {
      fprintf(file, "ROOM_BGM %s %lu %d\n",
              room.custom_bgm.file_path.c_str(),
              static_cast<unsigned long>(room.custom_bgm.sample_rate),
              room.custom_bgm.loop ? 1 : 0);
    }
    for (const auto& bg : room.backgrounds) {
      fprintf(file, "BG %u %s %s %u %u %u %ld %ld %ld\n",
              bg.layer, bg.bg_id.c_str(), bg.file_path.c_str(),
              bg.width, bg.height, bg.priority,
              static_cast<long>(bg.scroll_speed_x),
              static_cast<long>(bg.stream_total_width),
              static_cast<long>(bg.scroll_speed_y));
    }
    for (const auto& conn : room.connections) {
      fprintf(file, "DOOR %s %d %d %d %d %d\n",
              exit_side_to_str(conn.side),
              conn.span_min, conn.span_max,
              conn.target_room_id, conn.target_x, conn.target_y);
    }
    for (const auto& plat : room.platforms) {
      fprintf(file, "PLATFORM %s %d %d %u %u\n",
              plat.sprite_id.c_str(), plat.x, plat.y, plat.width, plat.height);
    }
    for (const auto& prop : room.props) {
      fprintf(file, "PROP %ld %s %d %d %u %u %u %ld %ld %d\n",
              static_cast<long>(prop.trigger_distance), prop.sprite_id.c_str(),
              prop.x, prop.y, prop.width, prop.height, prop.collider_radius,
              static_cast<long>(prop.velocity_x), static_cast<long>(prop.velocity_y), prop.hp);
    }
    for (const auto& enemy : room.enemies) {
      fprintf(file, "%s %ld %s %d %d %u %u %u %u %u %ld %d %d\n",
              enemy.is_boss ? "BOSS" : "ENEMY",
              static_cast<long>(enemy.trigger_distance), enemy.sprite_id.c_str(),
              enemy.x, enemy.y, enemy.width, enemy.height,
              enemy.num_frames, enemy.anim_speed, enemy.collider_radius,
              static_cast<long>(enemy.speed), enemy.hp, enemy.homing ? 1 : 0);
    }
    fprintf(file, "\n");
  }

  fclose(file);
  return true;
}
