#include "park.h"
#include "park_font.h"
#ifdef ARDUINO
#pragma GCC optimize("O2")
#include <esp_attr.h>
#include <esp_heap_caps.h>
#define AQ_IRAM IRAM_ATTR
#else
#define AQ_IRAM
#endif
#define AQ_INLINE __attribute__((always_inline)) inline
#include "scene.h"
#include "daylight.h"
#include "fish_guide.h"
#include "guide_text.h"
#include "fish_sprite_data.h"
#include "prop_sprite_data.h"
#include "wonder_sprite_data.h"
#include "v4_sprite_data.h"
#include "background_sprite_data.h"
#include "mini_qr.h"
#include <math.h>
#include <cstdio>
#include <cstring>
#include <algorithm>
namespace aquarium {
// Modular single-TU layout preserves full cross-helper IRAM_ATTR inlining & zero FPS overhead
// while keeping each subsystem cleanly organized and maintainable.
#include "scene_common.hpp"
#include "scene_interact.hpp"
#include "scene_step.hpp"
#include "scene_world.hpp"
namespace park { static void label(uint16_t*,int,int,const char*,uint16_t); }
#include "scene_ui.hpp"
#include "park_ui.hpp"
}
