#ifndef RENDERER_H
#define RENDERER_H

#include "raylib.h"
#include "world.h"

#include <stdbool.h>

#define RENDER_REGION_SIZE 32
#define RENDER_REGIONS_PER_AXIS (WORLD_WIDTH / RENDER_REGION_SIZE)
#define RENDER_REGION_COUNT (RENDER_REGIONS_PER_AXIS * RENDER_REGIONS_PER_AXIS)
#define MAX_REGION_MESHES 2

typedef struct RenderProp {
    int x;
    int y;
    int z;
    BlockType type;
} RenderProp;

typedef struct WorldRenderer {
    Model (*models)[BLOCK_TYPE_COUNT][MAX_REGION_MESHES];
    unsigned char (*modelCounts)[BLOCK_TYPE_COUNT];
    Model *interiorModels;
    unsigned char *interiorModelCounts;
    Texture2D textures[BLOCK_TYPE_COUNT];
    Texture2D signTextures[WORLD_MAX_BUILDINGS];
    Model signModels[WORLD_MAX_BUILDINGS];
    RenderProp *props;
    size_t propCount;
    float doorOpenAmount[WORLD_MAX_BUILDINGS][2];
    int quality;
} WorldRenderer;

bool WorldRendererBuild(WorldRenderer *renderer, const World *world, int quality);
void WorldRendererDraw(WorldRenderer *renderer, const World *world,
                       const Camera3D *camera, const Vector3 *playerPosition,
                       float lightLevel);
void WorldRendererUnload(WorldRenderer *renderer);

#endif
