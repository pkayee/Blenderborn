// The one place that compiles miniaudio, which decodes sound files and talks to the sound device.
#define STB_VORBIS_HEADER_ONLY
#include "extras/stb_vorbis.c"
#define MA_NO_ENCODING
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#undef STB_VORBIS_HEADER_ONLY
#include "extras/stb_vorbis.c"
