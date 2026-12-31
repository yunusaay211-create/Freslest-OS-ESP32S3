// Freslest Episode 1 admission checks. No unarchiving or UI state changes here.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "doomtype.h"
#include "g_game.h"
#include "sounds.h"

static inline int fl_episode_map(int episode, int map)
{
    return episode == 1 && map >= 1 && map <= 9;
}

static inline int fl_episode_music(int id)
{
    return (id >= mus_e1m1 && id <= mus_e1m9) || id == mus_intro ||
           id == mus_introa || id == mus_inter || id == mus_victor;
}

// Flash slots have a separate length and CRC check in freslest_save_read().
// A registered-game save can have the SAME rolling map signature as E1. Check
// the actual episode and level before changing any live state, even on a retry.
static inline int fl_episode_save(const unsigned char *data, size_t len, uint64_t signature)
{
    enum { desc = 24, ver = 16, players = 32, names = desc + ver + sizeof(uint64_t) };
    if (!data || len <= names || data[len-1] != 0xe6 ||
        memcmp(data + desc + ver, &signature, sizeof signature))
        return 0;
    const char *version = (const char *)data + desc;
    if (strncmp(version,"PrBoom 212",ver) && strncmp(version,"PrBoom 211",ver) &&
        strncmp(version,"PrBoom 210",ver))
        return 0;
    const unsigned char *end = memchr(data + names,0,len - names);
    if (!end || (size_t)(data + len - (end+1)) < 4 + players + 1 + GAME_OPTION_SIZE + 10)
        return 0;
    const unsigned char *p = end+1;
    if (p[0] >= MAX_COMPATIBILITY_LEVEL || (!strcmp(version,"PrBoom 211") && p[0] >= 15) ||
        p[1] > sk_nightmare || !fl_episode_map(p[2],p[3]))
        return 0;
    unsigned music = p[4 + players];
    return music == 255 || fl_episode_music(music);
}
