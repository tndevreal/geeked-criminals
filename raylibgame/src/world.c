#include "world.h"

#include <math.h>
#include <dirent.h>
#include <limits.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t Hash2D(int x, int z, uint32_t seed)
{
    uint32_t hash = seed;
    hash ^= (uint32_t)x * 0x8da6b343u;
    hash = (hash << 13) ^ hash;
    hash ^= (uint32_t)z * 0xd8163841u;
    hash *= 0xcb1ab31fu;
    hash ^= hash >> 16;
    return hash;
}

static float SmoothStep(float value)
{
    return value * value * (3.0f - 2.0f * value);
}

static float NoiseValue(int x, int z, uint32_t seed)
{
    return (float)(Hash2D(x, z, seed) & 0xffffu) / 32767.5f - 1.0f;
}

static float InterpolatedNoise(float x, float z, uint32_t seed)
{
    const int x0 = (int)floorf(x);
    const int z0 = (int)floorf(z);
    const float tx = SmoothStep(x - (float)x0);
    const float tz = SmoothStep(z - (float)z0);
    const float top = NoiseValue(x0, z0, seed) * (1.0f - tx) +
                      NoiseValue(x0 + 1, z0, seed) * tx;
    const float bottom = NoiseValue(x0, z0 + 1, seed) * (1.0f - tx) +
                         NoiseValue(x0 + 1, z0 + 1, seed) * tx;

    return top * (1.0f - tz) + bottom * tz;
}

static int SampleHeight(int x, int z, uint32_t seed)
{
    const float broad = InterpolatedNoise((float)x / 22.0f, (float)z / 22.0f, seed);
    const float detail = InterpolatedNoise((float)x / 8.0f, (float)z / 8.0f,
                                           seed ^ 0x9e3779b9u);
    int height = (int)lroundf(6.0f + broad * 2.5f + detail * 0.75f);

    if (height < 3) height = 3;
    if (height >= WORLD_HEIGHT) height = WORLD_HEIGHT - 1;
    return height;
}

static int SampleCityHeight(int x, int z, uint32_t seed, int width, int depth)
{
    int edgeDistance = x;
    if (z < edgeDistance) edgeDistance = z;
    if (width - 1 - x < edgeDistance) edgeDistance = width - 1 - x;
    if (depth - 1 - z < edgeDistance) edgeDistance = depth - 1 - z;

    const float blend = edgeDistance >= CITY_START ? 0.0f :
                        SmoothStep((float)(CITY_START - edgeDistance) /
                                   (float)CITY_START);
    const float broad = InterpolatedNoise((float)x / 52.0f, (float)z / 52.0f,
                                          seed ^ 0x7f4a7c15u);
    const float detail = InterpolatedNoise((float)x / 25.0f, (float)z / 25.0f,
                                           seed ^ 0x9e3779b9u);
    const float edgeHeight = 5.0f + broad * 2.2f + detail * 0.35f;
    int height = (int)lroundf(5.0f + (edgeHeight - 5.0f) * blend);
    if (height < 3) height = 3;
    return height;
}

static int SamplePreviousCityHeight(int x, int z, uint32_t seed)
{
    const int width = CHUNK_SIZE * WORLD_PREVIOUS_CITY_CHUNKS_X;
    const int depth = CHUNK_SIZE * WORLD_PREVIOUS_CITY_CHUNKS_Z;
    int edgeDistance = x;
    if (z < edgeDistance) edgeDistance = z;
    if (width - 1 - x < edgeDistance) edgeDistance = width - 1 - x;
    if (depth - 1 - z < edgeDistance) edgeDistance = depth - 1 - z;

    const float blend = edgeDistance >= PREVIOUS_CITY_START ? 0.0f :
        SmoothStep((float)(PREVIOUS_CITY_START - edgeDistance) /
                  (float)PREVIOUS_CITY_START);
    const float broad = InterpolatedNoise((float)x / 52.0f, (float)z / 52.0f,
                                          seed ^ 0x7f4a7c15u);
    const float detail = InterpolatedNoise((float)x / 25.0f, (float)z / 25.0f,
                                           seed ^ 0x9e3779b9u);
    const float edgeHeight = 5.0f + broad * 2.2f + detail * 0.35f;
    int height = (int)lroundf(5.0f + (edgeHeight - 5.0f) * blend);
    return height < 3 ? 3 : height;
}

static const Chunk *GetChunk(const World *world, int worldX, int worldZ)
{
    if (world == NULL || worldX < 0 || worldX >= WorldGetWidth(world) ||
        worldZ < 0 || worldZ >= WorldGetDepth(world)) {
        return NULL;
    }

    const int chunkX = worldX / CHUNK_SIZE;
    const int chunkZ = worldZ / CHUNK_SIZE;
    return &world->chunks[chunkZ * WORLD_CHUNKS_X + chunkX];
}

static Chunk *GetMutableChunk(World *world, int worldX, int worldZ)
{
    return (Chunk *)GetChunk(world, worldX, worldZ);
}

static void SetBlock(World *world, int x, int y, int z, BlockType type)
{
    if (y < 0 || y >= WORLD_HEIGHT) return;
    Chunk *chunk = GetMutableChunk(world, x, z);
    if (chunk == NULL) return;

    const int localX = x - chunk->originX;
    const int localZ = z - chunk->originZ;
    chunk->blocks[localZ][y][localX] = (uint8_t)type;
    if (type != BLOCK_AIR && y > chunk->columnHeights[localZ][localX]) {
        chunk->columnHeights[localZ][localX] = (uint8_t)y;
    }
}

static void FlattenHouseSite(World *world, int originX, int originZ, int size,
                             int baseHeight)
{
    for (int z = originZ; z < originZ + size; z++) {
        for (int x = originX; x < originX + size; x++) {
            const int oldHeight = WorldGetSurfaceHeight(world, x, z);
            for (int y = oldHeight + 1; y <= baseHeight; y++) {
                SetBlock(world, x, y, z, y == baseHeight ? BLOCK_GRASS : BLOCK_DIRT);
            }
            for (int y = baseHeight + 1; y <= oldHeight; y++) {
                SetBlock(world, x, y, z, BLOCK_AIR);
            }

            Chunk *chunk = GetMutableChunk(world, x, z);
            const int localX = x - chunk->originX;
            const int localZ = z - chunk->originZ;
            chunk->surfaceHeights[localZ][localX] = (uint8_t)baseHeight;
            chunk->columnHeights[localZ][localX] = (uint8_t)baseHeight;
            SetBlock(world, x, baseHeight, z, BLOCK_GRASS);
        }
    }
}

static void PlaceHouse(World *world, int originX, int originZ, int baseHeight,
                       int doorOnSouthSide)
{
    const int size = 7;
    FlattenHouseSite(world, originX, originZ, size, baseHeight);

    for (int z = 0; z < size; z++) {
        for (int x = 0; x < size; x++) {
            const int worldX = originX + x;
            const int worldZ = originZ + z;
            const int boundary = x == 0 || x == size - 1 ||
                                 z == 0 || z == size - 1;

            if (!boundary) SetBlock(world, worldX, baseHeight, worldZ, BLOCK_PLANK);

            if (boundary) {
                for (int y = baseHeight + 1; y <= baseHeight + 3; y++) {
                    const bool door = x == 3 &&
                        (doorOnSouthSide ? z == size - 1 : z == 0) &&
                        y <= baseHeight + 2;
                    if (door) continue;

                    const bool window = y == baseHeight + 2 &&
                        ((z == 0 || z == size - 1) && (x == 1 || x == size - 2));
                    SetBlock(world, worldX, y, worldZ,
                             window ? BLOCK_GLASS : BLOCK_WOOD);
                }
            }

            SetBlock(world, worldX, baseHeight + 4, worldZ, BLOCK_PLANK);
        }
    }

    SetBlock(world, originX + 2, baseHeight + 1, originZ + 2, BLOCK_FURNITURE);
    SetBlock(world, originX + 4, baseHeight + 1, originZ + 2, BLOCK_FURNITURE);
    SetBlock(world, originX + 2, baseHeight + 1, originZ + 4, BLOCK_FURNITURE);
    SetBlock(world, originX + 3, baseHeight + 1, originZ + 4, BLOCK_FURNITURE);

    if (world->buildingCount < WORLD_MAX_BUILDINGS) {
        world->buildings[world->buildingCount++] =
            (WorldBuilding){ originX, originZ, size, baseHeight, 1,
                             BUILDING_OFFICE, BLOCK_WOOD,
                             (unsigned char)doorOnSouthSide, 22, false };
    }
}

static void PlaceTallBuilding(World *world, int originX, int originZ, int size,
                              int baseHeight, int stories, int doorOnSouthSide)
{
    FlattenHouseSite(world, originX, originZ, size, baseHeight);

    for (int story = 0; story < stories; story++) {
        const int floorY = baseHeight + story * 3;
        for (int z = 0; z < size; z++) {
            for (int x = 0; x < size; x++) {
                const int worldX = originX + x;
                const int worldZ = originZ + z;
                const bool boundary = x == 0 || x == size - 1 ||
                                      z == 0 || z == size - 1;
                if (!boundary) SetBlock(world, worldX, floorY, worldZ, BLOCK_PLANK);

                if (boundary) {
                    for (int y = floorY + 1; y <= floorY + 2; y++) {
                        const bool door = story == 0 && x == size / 2 &&
                            (doorOnSouthSide ? z == size - 1 : z == 0);
                        if (door) continue;

                        const bool window = y == floorY + 2 &&
                            ((z == 0 || z == size - 1) &&
                             (x == 1 || x == size - 2));
                        SetBlock(world, worldX, y, worldZ,
                                 window ? BLOCK_GLASS : BLOCK_WOOD);
                    }
                }
            }
        }
    }

    const int roofY = baseHeight + stories * 3;
    for (int z = 0; z < size; z++) {
        for (int x = 0; x < size; x++) {
            SetBlock(world, originX + x, roofY, originZ + z, BLOCK_PLANK);
        }
    }

    SetBlock(world, originX + 2, baseHeight + 1, originZ + 2, BLOCK_FURNITURE);
    SetBlock(world, originX + size - 3, baseHeight + 1, originZ + 2, BLOCK_FURNITURE);
    SetBlock(world, originX + 2, baseHeight + 1, originZ + size - 3, BLOCK_FURNITURE);
    SetBlock(world, originX + 3, baseHeight + 1, originZ + size - 3, BLOCK_FURNITURE);

    if (world->buildingCount < WORLD_MAX_BUILDINGS) {
        world->buildings[world->buildingCount++] =
            (WorldBuilding){ originX, originZ, size, baseHeight, stories,
                             BUILDING_OFFICE, BLOCK_WOOD,
                             (unsigned char)doorOnSouthSide, 22, false };
    }
}

static void GenerateTerrain(World *world, int seed, int chunksX, int chunksZ,
                            int generatorVersion)
{
    memset(world, 0, sizeof(*world));
    world->seed = seed;
    world->generatorVersion = generatorVersion;
    world->chunksX = chunksX;
    world->chunksZ = chunksZ;
    world->timeOfDayMinutes = 8.0 * 60.0;
    world->money = 500;
    world->weatherOverride = -1;

    for (int chunkZ = 0; chunkZ < chunksZ; chunkZ++) {
        for (int chunkX = 0; chunkX < chunksX; chunkX++) {
            Chunk *chunk = &world->chunks[chunkZ * WORLD_CHUNKS_X + chunkX];
            chunk->originX = chunkX * CHUNK_SIZE;
            chunk->originZ = chunkZ * CHUNK_SIZE;

            for (int localZ = 0; localZ < CHUNK_SIZE; localZ++) {
                for (int localX = 0; localX < CHUNK_SIZE; localX++) {
                    const int x = chunk->originX + localX;
                    const int z = chunk->originZ + localZ;
                    const int height = generatorVersion >= 4 ?
                        SampleCityHeight(x, z, (uint32_t)seed,
                                         CHUNK_SIZE * chunksX,
                                         CHUNK_SIZE * chunksZ) :
                        generatorVersion == 3 ?
                        SamplePreviousCityHeight(x, z, (uint32_t)seed) :
                        SampleHeight(x, z, (uint32_t)seed);
                    chunk->surfaceHeights[localZ][localX] = (uint8_t)height;
                    chunk->columnHeights[localZ][localX] = (uint8_t)height;

                    for (int y = 0; y <= height; y++) {
                        BlockType type = BLOCK_STONE;
                        if (y == height) type = BLOCK_GRASS;
                        else if (y >= height - 2) type = BLOCK_DIRT;
                        chunk->blocks[localZ][y][localX] = (uint8_t)type;
                    }
                }
            }

        }
    }
}

static void WorldGenerateLegacy(World *world, int seed)
{
    GenerateTerrain(world, seed, WORLD_LEGACY_CHUNKS_X, WORLD_LEGACY_CHUNKS_Z, 1);
    const int firstX = 7;
    const int firstZ = 8;
    const int secondX = CHUNK_SIZE * WORLD_LEGACY_CHUNKS_X - 14;
    const int secondZ = CHUNK_SIZE * WORLD_LEGACY_CHUNKS_Z - 15;
    PlaceHouse(world, firstX, firstZ,
               WorldGetSurfaceHeight(world, firstX + 3, firstZ + 3), 0);
    PlaceHouse(world, secondX, secondZ,
               WorldGetSurfaceHeight(world, secondX + 3, secondZ + 3), 1);
}

static void SetSurfaceBlock(World *world, int x, int z, BlockType type)
{
    const int height = WorldGetSurfaceHeight(world, x, z);
    if (height >= 0) SetBlock(world, x, height, z, type);
}

static void PaintCityStreets(World *world, int cityEnd)
{
    for (int z = CITY_START; z < cityEnd; z++) {
        const int roadZ = (z - CITY_START) % 32;
        for (int x = CITY_START; x < cityEnd; x++) {
            const int roadX = (x - CITY_START) % 32;
            const bool verticalRoad = roadX < 8;
            const bool horizontalRoad = roadZ < 8;
            BlockType surface = BLOCK_GRASS;

            if (verticalRoad || horizontalRoad) {
                surface = BLOCK_ASPHALT;
                if (verticalRoad && roadX % 2 == 0 && roadZ >= 2 && roadZ <= 6) {
                    surface = BLOCK_CROSSWALK;
                } else if (horizontalRoad && roadZ % 2 == 0 &&
                           roadX >= 2 && roadX <= 6) {
                    surface = BLOCK_CROSSWALK;
                }
            } else if ((roadX >= 8 && roadX <= 10) ||
                       (roadZ >= 8 && roadZ <= 10)) {
                surface = BLOCK_SIDEWALK;
            }

            SetSurfaceBlock(world, x, z, surface);
        }
    }
}

static void PlaceCityPark(World *world, int originX, int originZ, int baseHeight)
{
    const int size = 18;
    if (world->parkCount >= WORLD_MAX_PARKS) return;
    world->parks[world->parkCount++] = (WorldPark){ originX, originZ, size };

    const int treeOffsets[4][2] = {
        { 3, 3 }, { size - 4, 3 }, { 3, size - 4 }, { size - 4, size - 4 }
    };
    for (int tree = 0; tree < 4; tree++) {
        const int treeX = originX + treeOffsets[tree][0];
        const int treeZ = originZ + treeOffsets[tree][1];
        for (int y = 1; y <= 4; y++) {
            SetBlock(world, treeX, baseHeight + y, treeZ, BLOCK_TREE);
        }
        for (int dz = -2; dz <= 2; dz++) {
            for (int dx = -2; dx <= 2; dx++) {
                if (abs(dx) + abs(dz) > 3) continue;
                SetBlock(world, treeX + dx, baseHeight + 4, treeZ + dz, BLOCK_LEAF);
                if (abs(dx) + abs(dz) <= 2) {
                    SetBlock(world, treeX + dx, baseHeight + 5, treeZ + dz,
                             BLOCK_LEAF);
                }
            }
        }
    }

    const int benchX = originX + size / 2;
    const int benchZ = originZ + size / 2;
    SetBlock(world, benchX, baseHeight + 1, benchZ, BLOCK_BENCH);
    SetBlock(world, benchX + 1, baseHeight + 1, benchZ, BLOCK_BENCH);
    SetBlock(world, benchX, baseHeight + 2, benchZ, BLOCK_WOOD);
    SetBlock(world, benchX + 1, baseHeight + 2, benchZ, BLOCK_WOOD);
}

static bool IsBuildingDoor(int side, int x, int z, int center, int size)
{
    if (side == 0) return z == 0 && x == center;
    if (side == 1) return z == size - 1 && x == center;
    if (side == 2) return x == 0 && z == center;
    return x == size - 1 && z == center;
}

static bool IsShopBuilding(WorldBuildingKind kind)
{
    return kind == BUILDING_FOOD_SHOP ||
           kind == BUILDING_VEHICLE_DEALERSHIP ||
           kind == BUILDING_WEAPON_SHOP ||
           kind == BUILDING_SKETCHY_DEALER ||
           kind == BUILDING_GENERAL_STORE;
}

static void PlaceCityBuilding(World *world, int originX, int originZ, int size,
                              int baseHeight, int stories, WorldBuildingKind kind,
                              BlockType material, int doorSide, int layoutVersion)
{
    FlattenHouseSite(world, originX, originZ, size, baseHeight);
    const int center = size / 2;
    const int facadeVariation = (originX / 32 + originZ / 32) % 4;
    const int floorHeight = 4;

    for (int story = 0; story < stories; story++) {
        const int floorY = baseHeight + story * floorHeight;
        const int inset = kind == BUILDING_SKYSCRAPER && story >= stories - 2 &&
                          ((originX / 32 + originZ / 32) % 2 == 0) ? 2 : 0;
        for (int z = inset; z < size - inset; z++) {
            for (int x = inset; x < size - inset; x++) {
                const int worldX = originX + x;
                const int worldZ = originZ + z;
                const bool boundary = x == inset || x == size - 1 - inset ||
                                      z == inset || z == size - 1 - inset;
                if (!boundary || layoutVersion >= 6) {
                    SetBlock(world, worldX, floorY, worldZ,
                             layoutVersion >= 5 && kind == BUILDING_HOME ?
                             BLOCK_PLANK :
                             layoutVersion >= 5 && kind == BUILDING_SCHOOL ?
                             BLOCK_SIDEWALK : BLOCK_CONCRETE);
                }
                if (!boundary) continue;

                for (int y = floorY + 1; y <= floorY + 3; y++) {
                    if (story == 0 &&
                        IsBuildingDoor(doorSide, x, z, center, size)) {
                        SetBlock(world, worldX, y, worldZ, BLOCK_DOOR);
                        continue;
                    }

                    const bool window = y >= floorY + 2 &&
                        (((z == inset || z == size - 1 - inset) &&
                          ((x + facadeVariation) % 5 == 1 ||
                           (x + facadeVariation) % 5 == 2)) ||
                         ((x == inset || x == size - 1 - inset) &&
                          ((z + facadeVariation) % 5 == 1 ||
                           (z + facadeVariation) % 5 == 2)));
                    SetBlock(world, worldX, y, worldZ,
                             window ? BLOCK_GLASS : material);
                }
            }
        }
    }

    const int roofY = baseHeight + stories * floorHeight;
    const int roofInset = kind == BUILDING_SKYSCRAPER && stories >= 2 &&
                          ((originX / 32 + originZ / 32) % 2 == 0) ? 2 : 0;
    for (int z = roofInset; z < size - roofInset; z++) {
        for (int x = roofInset; x < size - roofInset; x++) {
            SetBlock(world, originX + x, roofY, originZ + z,
                     layoutVersion >= 5 && kind == BUILDING_HOME ?
                     BLOCK_PLANK : BLOCK_CONCRETE);
        }
    }
    if (kind == BUILDING_SKYSCRAPER && stories >= 16) {
        SetBlock(world, originX + center, roofY + 1, originZ + center, BLOCK_DOOR);
        SetBlock(world, originX + center, roofY + 2, originZ + center, BLOCK_DOOR);
    }

    SetBlock(world, originX + 2, baseHeight + 1, originZ + 2, BLOCK_FURNITURE);
    SetBlock(world, originX + size - 3, baseHeight + 1, originZ + 2, BLOCK_FURNITURE);
    for (int story = 0; story < stories - 1; story++) {
        const int floorY = baseHeight + story * floorHeight;
        for (int step = 0; step < floorHeight; step++) {
            SetBlock(world, originX + 2 + step, floorY + step + 1,
                     originZ + 2, BLOCK_STAIRS);
        }
        SetBlock(world, originX + center, floorY + 1, originZ + center,
                 BLOCK_ELEVATOR);
        if (kind == BUILDING_SKYSCRAPER) {
            for (int railY = floorY + 1; railY <= floorY + floorHeight; railY++) {
                SetBlock(world, originX + center + 1, railY, originZ + center,
                         BLOCK_METAL);
            }
        }
    }
    if (kind == BUILDING_HOME) {
        SetBlock(world, originX + 3, baseHeight + 1, originZ + 3, BLOCK_BED);
        if (layoutVersion >= 5) {
            SetBlock(world, originX + 5, baseHeight + 1, originZ + 2, BLOCK_FURNITURE);
            SetBlock(world, originX + 6, baseHeight + 1, originZ + 2, BLOCK_FURNITURE);
            SetBlock(world, originX + 7, baseHeight + 1, originZ + 2, BLOCK_FURNITURE);
        }
    }
    if (kind == BUILDING_SCHOOL && layoutVersion >= 5) {
        const int center = size / 2;
        for (int story = 0; story < stories; story++) {
            const int floorY = baseHeight + story * floorHeight;
            for (int offset = 2; offset < size - 2; offset++) {
                if (offset != center - 1 && offset != center) {
                    SetBlock(world, originX + center, floorY + 1,
                             originZ + offset, BLOCK_BRICK);
                    SetBlock(world, originX + offset, floorY + 1,
                             originZ + center, BLOCK_BRICK);
                }
            }
            for (int roomZ = 0; roomZ < 2; roomZ++) {
                for (int roomX = 0; roomX < 2; roomX++) {
                    for (int row = 0; row < 2; row++) {
                        const int deskX = originX + (roomX == 0 ? 3 : center + 2);
                        const int deskZ = originZ + (roomZ == 0 ? 3 + row * 2 :
                                                               center + 2 + row * 2);
                        SetBlock(world, deskX, floorY + 1, deskZ,
                                 BLOCK_FURNITURE);
                        SetBlock(world, deskX, floorY + 2, deskZ + 1, BLOCK_BENCH);
                    }
                }
            }
            SetBlock(world, originX + center, floorY + 1, originZ + 2,
                     BLOCK_REGISTER);
        }
    }
    if (kind == BUILDING_FOOD_SHOP || kind == BUILDING_WEAPON_SHOP ||
        kind == BUILDING_GENERAL_STORE) {
        SetBlock(world, originX + size - 3, baseHeight + 1, originZ + 2,
                 BLOCK_REGISTER);
    }
    if (kind == BUILDING_FOOD_SHOP || kind == BUILDING_VEHICLE_DEALERSHIP) {
        for (int x = center - 2; x <= center + 2; x++) {
            SetBlock(world, originX + x, baseHeight + 1, originZ + size / 2,
                     BLOCK_BENCH);
        }
    }

    if (world->buildingCount < WORLD_MAX_BUILDINGS) {
        world->buildings[world->buildingCount++] =
            (WorldBuilding){ originX, originZ, size, baseHeight, stories, kind,
                             material, (unsigned char)doorSide, 22,
                             kind == BUILDING_SKYSCRAPER && stories >= 16 };
    }
}

static void InitializeCityActors(World *world)
{
    const int cityEnd = world->generatorVersion >= 7 ?
                        WORLD_V7_CITY_END : CITY_END;
    const float cityLength = (float)(cityEnd - CITY_START);
    const int pedestrianCount = WorldGetPedestrianCount(world);
    const int trafficCount = WorldGetTrafficCount(world);
    const int pedestrianLaneCount = world->generatorVersion >= 7 ? 7 : 5;
    const int trafficLaneCount = world->generatorVersion >= 7 ? 7 : 4;
    for (int index = 0; index < pedestrianCount; index++) {
        const uint32_t hash = Hash2D(index, 0, (uint32_t)world->seed);
        WorldPedestrian *pedestrian = &world->pedestrians[index];
        pedestrian->horizontal = index < pedestrianCount / 2;
        pedestrian->lane = (unsigned char)(index % pedestrianLaneCount);
        pedestrian->progress = (float)(hash % (uint32_t)(cityLength * 2.0f));
        pedestrian->speed = 1.0f + (float)((hash >> 12) % 100u) / 100.0f;
        pedestrian->health = 100;
    }

    for (int index = 0; index < trafficCount; index++) {
        const uint32_t hash = Hash2D(index, 1, (uint32_t)world->seed);
        WorldTrafficCar *car = &world->traffic[index];
        car->horizontal = index < trafficCount / 2;
        car->lane = (unsigned char)(index % trafficLaneCount);
        car->progress = (float)(hash % (uint32_t)cityLength);
        car->speed = 5.0f + (float)((hash >> 12) % 70u) / 10.0f;
        car->color = (unsigned char)((hash >> 24) % 5u);
    }

    WorldUpdateActors(world, 0.0f);
}

static void WorldGenerateCity(World *world, int seed, int layoutVersion)
{
    const bool expanded = layoutVersion >= 7;
    const int chunksX = expanded ? WORLD_CHUNKS_X : WORLD_V6_CHUNKS_X;
    const int chunksZ = expanded ? WORLD_CHUNKS_Z : WORLD_V6_CHUNKS_Z;
    const int cells = expanded ? 7 : 6;
    const int cityEnd = expanded ? WORLD_V7_CITY_END : CITY_END;
    GenerateTerrain(world, seed, chunksX, chunksZ, layoutVersion);
    PaintCityStreets(world, cityEnd);

    for (int cellZ = 0; cellZ < cells; cellZ++) {
        for (int cellX = 0; cellX < cells; cellX++) {
            const int index = cellZ * cells + cellX;
            const int originX = CITY_START + cellX * 32 + 11;
            const int originZ = CITY_START + cellZ * 32 + 11;
            const int baseHeight = WorldGetSurfaceHeight(world, originX + 8,
                                                         originZ + 8);
            const bool park = expanded ?
                (index == 5 || index == 17 || index == 31 || index == 43) :
                (index == 5 || index == 10 || index == 20 || index == 25);
            if (park) {
                PlaceCityPark(world, originX, originZ, baseHeight);
                continue;
            }

            const uint32_t hash = Hash2D(cellX, cellZ, (uint32_t)seed);
            WorldBuildingKind kind;
            if (expanded) {
                if (index == 2 || index == 4 || index == 8 || index == 12 ||
                    index == 16 || index == 20 || index == 24 || index == 27 ||
                    index == 30 || index == 33 || index == 34 || index == 37 ||
                    index == 42 || index == 45) continue;
                if (index == 0 || index == 14) kind = BUILDING_FOOD_SHOP;
                else if (index == 3) kind = BUILDING_VEHICLE_DEALERSHIP;
                else if (index == 7 || index == 21) kind = BUILDING_WEAPON_SHOP;
                else if (index == 10 || index == 28) kind = BUILDING_GENERAL_STORE;
                else if (index == 41) kind = BUILDING_SCHOOL;
                else if (index == 48) kind = BUILDING_HOME;
                else kind = (index == 1 || index == 6 || index == 9 ||
                             index == 13 || index == 19 || index == 23 ||
                             index == 26 || index == 32 || index == 36 ||
                             index == 40 || index == 46 || (hash & 3u) != 0) ?
                            BUILDING_SKYSCRAPER : BUILDING_OFFICE;
            } else {
                kind = index == 0 ? BUILDING_FOOD_SHOP :
                index == 3 ? BUILDING_VEHICLE_DEALERSHIP :
                index == 6 ? BUILDING_WEAPON_SHOP :
                index == 9 ? BUILDING_GENERAL_STORE :
                index == 12 ? BUILDING_FOOD_SHOP :
                index == 15 ? BUILDING_WEAPON_SHOP :
                layoutVersion >= 5 && index == 31 ? BUILDING_SCHOOL :
                index == 35 ? BUILDING_HOME :
                index == 34 ? BUILDING_SKETCHY_DEALER :
                (index == 1 || index == 2 || index == 4 || index == 7 ||
                 index == 8 || index == 11 || index == 13 || index == 14 ||
                 index == 16 || index == 17 || index == 18 || index == 19 ||
                 index == 21 || index == 22 || index == 23 || index == 24 ||
                 index == 26 || index == 27 || index == 28 || index == 29 ||
                 index == 30 || index == 31 || index == 32 || index == 33 ||
                 index == 34) ?
                BUILDING_SKYSCRAPER : BUILDING_OFFICE;
                if (index == 34) continue;
            }

            const int size = layoutVersion >= 5 && kind == BUILDING_HOME ? 11 :
                             kind == BUILDING_SCHOOL ? 18 :
                             kind == BUILDING_HOME ? 17 :
                             kind == BUILDING_FOOD_SHOP ||
                             kind == BUILDING_VEHICLE_DEALERSHIP ||
                             kind == BUILDING_WEAPON_SHOP ||
                             kind == BUILDING_GENERAL_STORE ? 14 :
                             13 + (int)(hash % 6u);
            const int stories = layoutVersion >= 6 && IsShopBuilding(kind) ? 1 :
                kind == BUILDING_SKYSCRAPER ?
                12 + (int)((hash >> 8) % 7u) :
                kind == BUILDING_OFFICE ? 3 + (int)((hash >> 8) % 5u) :
                kind == BUILDING_SCHOOL ? 2 :
                kind == BUILDING_HOME ? 1 : 2;
            const BlockType materials[] = {
                BLOCK_CONCRETE, BLOCK_BRICK, BLOCK_METAL
            };
            const BlockType material = layoutVersion >= 6 &&
                kind == BUILDING_FOOD_SHOP ? BLOCK_BRICK :
                layoutVersion >= 6 && kind == BUILDING_WEAPON_SHOP ? BLOCK_WOOD :
                layoutVersion >= 6 && kind == BUILDING_GENERAL_STORE ? BLOCK_SIDEWALK :
                layoutVersion >= 6 && (kind == BUILDING_SKETCHY_DEALER ||
                                       kind == BUILDING_VEHICLE_DEALERSHIP) ?
                BLOCK_METAL :
                layoutVersion >= 5 && kind == BUILDING_HOME ? BLOCK_WOOD :
                materials[(hash >> 20) % 3u];
            const int doorSide = (cellX + cellZ) % 2 == 0 ? 0 : 2;
            PlaceCityBuilding(world, originX, originZ, size, baseHeight, stories,
                              kind, material, doorSide, layoutVersion);
            if (kind == BUILDING_HOME) {
                world->homeX = originX + 3;
                world->homeZ = originZ + 3;
                world->homeY = baseHeight + 2;
            }
        }
    }

    const WorldPark *dealerPark = &world->parks[0];
    const int dealerX = layoutVersion >= 5 ?
                        dealerPark->originX + dealerPark->size + 1 :
                        dealerPark->originX + 6;
    const int dealerZ = dealerPark->originZ + (layoutVersion >= 5 ? 5 : 6);
    PlaceCityBuilding(world, dealerX, dealerZ, 7,
                      WorldGetSurfaceHeight(world, dealerX + 3, dealerZ + 3),
                      1, BUILDING_SKETCHY_DEALER, BLOCK_METAL,
                      layoutVersion >= 5 ? 2 : 0, layoutVersion);
    for (int index = 0; index < world->buildingCount; index++) {
        if (world->buildings[index].kind == BUILDING_HOME) {
            world->homeX = world->buildings[index].originX + 3;
            world->homeZ = world->buildings[index].originZ + 3;
            world->homeY = world->buildings[index].baseHeight + 2;
        }
    }

    for (int x = 0; x < WorldGetWidth(world); x++) {
        for (int z = 0; z < WorldGetDepth(world); z++) {
            if (x != 0 && z != 0 && x != WorldGetWidth(world) - 1 &&
                z != WorldGetDepth(world) - 1) continue;
            const int ground = WorldGetSurfaceHeight(world, x, z);
            for (int y = ground + 1; y <= ground + 5; y++) {
                SetBlock(world, x, y, z, BLOCK_BARRIER);
            }
        }
    }

    for (int index = 0; index < world->buildingCount; index++) {
        WorldBuilding *building = &world->buildings[index];
        building->closeHour = (unsigned char)(21 +
            (Hash2D(building->originX, building->originZ,
                    (uint32_t)world->seed) % 3u));
        building->roofAccessible =
            building->kind == BUILDING_SKYSCRAPER &&
            (Hash2D(building->originX, building->originZ,
                    (uint32_t)world->seed) % 3u == 0);
    }

    world->health = 100;
    if (expanded) world->money = 100;
    world->activeQuest = -1;
    world->questStage = 0;
    world->schoolDayRecord = 0;
    world->schoolClassesAttended = 0;
    world->schoolDaysCompleted = 0;
    world->schoolArrivalDay = -1;
    InitializeCityActors(world);
}

static void WorldGeneratePreviousCity(World *world, int seed)
{
    GenerateTerrain(world, seed, WORLD_PREVIOUS_CITY_CHUNKS_X,
                    WORLD_PREVIOUS_CITY_CHUNKS_Z, 3);
    const int size = 11;
    const int margin = 14;
    const int farEdge = WorldGetWidth(world) - margin - size;
    const int farDepth = WorldGetDepth(world) - margin - size;
    const struct {
        int x;
        int z;
        int stories;
        int southDoor;
    } sites[] = {
        { margin, margin, 3, 0 },
        { farEdge, margin, 2, 1 },
        { margin, farDepth, 2, 0 },
        { farEdge, farDepth, 4, 1 }
    };
    for (size_t index = 0; index < sizeof(sites) / sizeof(sites[0]); index++) {
        const int baseHeight = WorldGetSurfaceHeight(world,
            sites[index].x + size / 2, sites[index].z + size / 2);
        PlaceTallBuilding(world, sites[index].x, sites[index].z, size,
                          baseHeight, sites[index].stories, sites[index].southDoor);
    }
}

static void WorldGenerateVersion(World *world, int seed, int generatorVersion)
{
    if (generatorVersion == 1) {
        WorldGenerateLegacy(world, seed);
        return;
    }
    if (generatorVersion == 3) {
        WorldGeneratePreviousCity(world, seed);
        return;
    }
    if (generatorVersion == 4) {
        WorldGenerateCity(world, seed, 4);
        return;
    }
    if (generatorVersion >= 5 && generatorVersion <= 7) {
        WorldGenerateCity(world, seed, generatorVersion);
        return;
    }

    GenerateTerrain(world, seed, WORLD_V2_CHUNKS_X, WORLD_V2_CHUNKS_Z, 2);
    const int buildingSize = 11;
    const int margin = 14;
    const int farEdge = WorldGetWidth(world) - margin - buildingSize;
    const int farDepth = WorldGetDepth(world) - margin - buildingSize;
    const struct {
        int x;
        int z;
        int stories;
        int southDoor;
    } sites[] = {
        { margin, margin, 3, 0 },
        { farEdge, margin, 2, 1 },
        { margin, farDepth, 2, 0 },
        { farEdge, farDepth, 4, 1 }
    };

    for (size_t index = 0; index < sizeof(sites) / sizeof(sites[0]); index++) {
        const int baseHeight = WorldGetSurfaceHeight(world, sites[index].x + buildingSize / 2,
                                                     sites[index].z + buildingSize / 2);
        PlaceTallBuilding(world, sites[index].x, sites[index].z, buildingSize,
                          baseHeight, sites[index].stories, sites[index].southDoor);
    }
}

void WorldGenerate(World *world, int seed)
{
    if (world == NULL) return;
    WorldGenerateVersion(world, seed, 7);
}

void WorldUpdateActors(World *world, float deltaTime)
{
    if (world == NULL || world->generatorVersion < 4 || deltaTime < 0.0f) return;
    const int cityEnd = world->generatorVersion >= 7 ?
                        WORLD_V7_CITY_END : CITY_END;
    const float cityLength = (float)(cityEnd - CITY_START);
    const float cycleLength = cityLength * 2.0f;
    for (int index = 0; index < WorldGetPedestrianCount(world); index++) {
        WorldPedestrian *pedestrian = &world->pedestrians[index];
        if (pedestrian->downTimer > 0.0f) {
            pedestrian->downTimer -= deltaTime;
            if (pedestrian->downTimer <= 0.0f) {
                pedestrian->health = 100;
                pedestrian->downTimer = 0.0f;
            }
            continue;
        }
        pedestrian->progress = fmodf(pedestrian->progress +
                                     pedestrian->speed * deltaTime, cycleLength);
        const float distance = pedestrian->progress <= cityLength ?
                               pedestrian->progress :
                               cycleLength - pedestrian->progress;
        const float coordinate = (float)CITY_START + distance;
        const float lane = (float)(CITY_START + 9 + pedestrian->lane * 32);
        pedestrian->x = pedestrian->horizontal ? coordinate : lane;
        pedestrian->z = pedestrian->horizontal ? lane : coordinate;
    }

    for (int index = 0; index < WorldGetTrafficCount(world); index++) {
        WorldTrafficCar *car = &world->traffic[index];
        car->progress = fmodf(car->progress + car->speed * deltaTime, cityLength);
        const float coordinate = (float)CITY_START + car->progress;
        const float lane = (float)(CITY_START + 3 + car->lane * 32);
        car->x = car->horizontal ? coordinate : lane;
        car->z = car->horizontal ? lane : coordinate;
    }
}

void WorldAdvanceTime(World *world, float realSeconds)
{
    if (world == NULL || realSeconds <= 0.0f) return;

    world->elapsedGameMinutes += realSeconds;
    world->timeOfDayMinutes = fmod(world->timeOfDayMinutes + realSeconds, 24.0 * 60.0);
}

WorldWeather WorldGetWeather(const World *world)
{
    if (world == NULL) return WEATHER_CLEAR;
    if (world->weatherOverride >= WEATHER_CLEAR &&
        world->weatherOverride <= WEATHER_RAIN) {
        return (WorldWeather)world->weatherOverride;
    }

    const int seedOffset = (int)((uint32_t)world->seed % 3u);
    const int phase = ((int)(world->elapsedGameMinutes / 180.0) + seedOffset) % 3;
    return (WorldWeather)phase;
}

int WorldGetSchoolDay(const World *world)
{
    if (world == NULL || world->generatorVersion < 5) return 0;
    return (int)((world->elapsedGameMinutes + 8.0 * 60.0) /
                 (24.0 * 60.0));
}

int WorldGetSchoolClass(const World *world)
{
    if (world == NULL) return -1;
    const double minute = world->timeOfDayMinutes;
    if (minute < 8.0 * 60.0 || minute >= 12.0 * 60.0) return -1;
    return (int)((minute - 8.0 * 60.0) / 60.0);
}

bool WorldIsSchoolDay(const World *world)
{
    return world != NULL && world->generatorVersion >= 5 &&
           WorldGetSchoolDay(world) % 2 == 0;
}

bool WorldTeacherIsLooking(const World *world)
{
    if (world == NULL) return true;
    return fmod(world->elapsedGameMinutes, 12.0) < 8.0;
}

int WorldInventoryCount(const World *world, WorldItemType item)
{
    if (world == NULL || item <= ITEM_NONE || item >= ITEM_COUNT) return 0;
    int count = 0;
    for (int slot = 0; slot < WORLD_INVENTORY_SLOTS; slot++) {
        if (world->inventory[slot].item == item) {
            count += world->inventory[slot].count;
        }
    }
    return count;
}

bool WorldInventoryAdd(World *world, WorldItemType item, int count)
{
    if (world == NULL || item <= ITEM_NONE || item >= ITEM_COUNT || count <= 0) {
        return false;
    }

    int capacity = 0;
    for (int slot = 0; slot < WORLD_INVENTORY_SLOTS; slot++) {
        const WorldInventorySlot *entry = &world->inventory[slot];
        if (entry->item == item) capacity += 255 - entry->count;
        if (entry->item == ITEM_NONE) capacity += 255;
    }
    if (count > capacity) return false;

    int remaining = count;
    for (int slot = 0; slot < WORLD_INVENTORY_SLOTS && remaining > 0; slot++) {
        WorldInventorySlot *entry = &world->inventory[slot];
        if (entry->item != item || entry->count >= 255) continue;
        const int added = remaining < 255 - entry->count ?
                          remaining : 255 - entry->count;
        entry->count = (unsigned char)(entry->count + added);
        remaining -= added;
    }
    for (int slot = 0; slot < WORLD_INVENTORY_SLOTS && remaining > 0; slot++) {
        WorldInventorySlot *entry = &world->inventory[slot];
        if (entry->item != ITEM_NONE) continue;
        const int added = remaining < 255 ? remaining : 255;
        entry->item = item;
        entry->count = (unsigned char)added;
        remaining -= added;
    }
    world->foodCount = WorldInventoryCount(world, ITEM_FOOD);
    world->weaponCount = WorldInventoryCount(world, ITEM_BAT);
    if (item == ITEM_ROOF_KEY) {
        world->hasMasterKey = true;
        world->hasRoofKey = true;
    }
    return remaining == 0;
}

bool WorldInventoryRemove(World *world, WorldItemType item, int count)
{
    if (world == NULL || item <= ITEM_NONE || item >= ITEM_COUNT || count <= 0 ||
        WorldInventoryCount(world, item) < count) return false;

    int remaining = count;
    for (int slot = WORLD_INVENTORY_SLOTS - 1; slot >= 0 && remaining > 0;
         slot--) {
        WorldInventorySlot *entry = &world->inventory[slot];
        if (entry->item != item) continue;
        const int removed = remaining < entry->count ? remaining : entry->count;
        entry->count = (unsigned char)(entry->count - removed);
        remaining -= removed;
        if (entry->count == 0) entry->item = ITEM_NONE;
    }
    world->foodCount = WorldInventoryCount(world, ITEM_FOOD);
    world->weaponCount = WorldInventoryCount(world, ITEM_BAT);
    return remaining == 0;
}

int WorldSave(const World *world, const char *path)
{
    if (world == NULL || path == NULL ||
        (world->generatorVersion < 1 || world->generatorVersion > 7)) {
        return 0;
    }

    char temporaryPath[1024];
    const int pathLength = snprintf(temporaryPath, sizeof(temporaryPath),
                                    "%s.tmp", path);
    if (pathLength < 0 || (size_t)pathLength >= sizeof(temporaryPath)) return 0;

    FILE *file = fopen(temporaryPath, "w");
    if (file == NULL) return 0;

    int written = fprintf(file,
        "VOXEL_FRONTIER_WORLD 8 %d %d %.9f %.9f %u %u %u %u "
        "%d %d %d %d %d %d %.3f %d %d %d %d %d %d %d %d "
        "%.3f %.3f %d %.3f %.3f %.3f %.3f %.3f %d %d",
                                world->generatorVersion, world->seed,
                                world->timeOfDayMinutes, world->elapsedGameMinutes,
                                world->visitedBuildingMask,
                                world->completedQuestMask, world->visitedParkMask,
                                world->robbedStoreMask, world->money, world->foodCount,
                                world->weaponCount, world->health, world->questStage,
                                world->activeQuest, world->distanceTravelled,
                                world->vehicleOwned, world->hasMasterKey,
                                world->hasRoofKey, world->visitedRoof, world->sleptAtHome,
                                world->homeX, world->homeZ, world->homeY,
                                world->crimeWarningTimer, world->policeResponseTimer,
                                world->policeActive, world->policeX, world->policeZ,
                                world->crimeWitnessX, world->crimeWitnessZ,
                                world->crimeWitnessRange, world->schoolDayRecord,
                                world->schoolClassesAttended) >= 0;
    for (int slot = 0; written && slot < WORLD_INVENTORY_SLOTS; slot++) {
        written = fprintf(file, " %d %u",
                          (int)world->inventory[slot].item,
                          (unsigned int)world->inventory[slot].count) >= 0;
    }
    if (written) {
        written = fprintf(file, " %u %d %d %.3f %.3f %.3f %d %d %d %d %d",
                          world->vehicleOwnershipMask,
                          world->selectedVehicleType,
                          world->weatherOverride,
                          world->dealerArrivalMinutes,
                          world->dealerMeetX, world->dealerMeetZ,
                          world->dealerTextPending, world->dealerArrived,
                          world->dealerTextCount,
                          world->schoolDaysCompleted,
                          world->schoolArrivalDay) >= 0;
    }
    if (written) written = fputc('\n', file) != EOF;
    const int closed = fclose(file) == 0;
    if (!written || !closed || rename(temporaryPath, path) != 0) {
        remove(temporaryPath);
        return 0;
    }

    return 1;
}

int WorldLoad(World *world, const char *path)
{
    if (world == NULL || path == NULL) return 0;

    FILE *file = fopen(path, "r");
    if (file == NULL) return 0;

    char signature[32];
    unsigned int saveVersion;
    int read = fscanf(file, "%31s %u", signature, &saveVersion);
    int generatorVersion = 1;
    int seed = 0;
    double timeOfDayMinutes = 8.0 * 60.0;
    double elapsedGameMinutes = 0.0;
    double distanceTravelled = 0.0;
    unsigned int visitedBuildingMask = 0;
    unsigned int completedQuestMask = 0;
    unsigned int visitedParkMask = 0;
    int money = 500;
    int foodCount = 0;
    int weaponCount = 0;
    int health = 100;
    int questStage = 0;
    int activeQuest = -1;
    int vehicleOwned = 0;
    int hasMasterKey = 0;
    int hasRoofKey = 0;
    int visitedRoof = 0;
    int sleptAtHome = 0;
    int homeX = 0;
    int homeZ = 0;
    int homeY = 0;
    float crimeWarningTimer = 0.0f;
    float policeResponseTimer = 0.0f;
    int policeActive = 0;
    float policeX = 0.0f;
    float policeZ = 0.0f;
    unsigned int robbedStoreMask = 0;
    float crimeWitnessX = 0.0f;
    float crimeWitnessZ = 0.0f;
    float crimeWitnessRange = 0.0f;
    int schoolDayRecord = -1;
    int schoolClassesAttended = 0;
    double dealerArrivalMinutes = 0.0;
    float dealerMeetX = 0.0f;
    float dealerMeetZ = 0.0f;
    int dealerTextPending = 0;
    int dealerArrived = 0;
    int dealerTextCount = 0;
    int schoolDaysCompleted = 0;
    int schoolArrivalDay = -1;
    unsigned int vehicleOwnershipMask = 0;
    int selectedVehicleType = VEHICLE_NONE;
    int weatherOverride = -1;
    int inventoryValues[WORLD_INVENTORY_SLOTS][2] = { { 0 } };
    if (read == 2 && saveVersion == 1) {
        read = fscanf(file, "%d", &seed) == 1 ? 3 : 0;
    } else if (read == 2 && saveVersion == 2) {
        read = fscanf(file, "%d %d %lf %lf", &generatorVersion, &seed,
                      &timeOfDayMinutes, &elapsedGameMinutes) == 4 ? 3 : 0;
    } else if (read == 2 && saveVersion == 3) {
        read = fscanf(file, "%d %d %lf %lf %u", &generatorVersion, &seed,
                      &timeOfDayMinutes, &elapsedGameMinutes,
                      &visitedBuildingMask) == 5 ? 3 : 0;
    } else if (read == 2 && saveVersion == 4) {
        read = fscanf(file, "%d %d %lf %lf %u %u %u %d %d %lf %d",
                      &generatorVersion, &seed, &timeOfDayMinutes,
                      &elapsedGameMinutes, &visitedBuildingMask,
                      &completedQuestMask, &visitedParkMask, &money,
                      &foodCount, &distanceTravelled, &vehicleOwned) == 11 ? 3 : 0;
    } else if (read == 2 && saveVersion == 5) {
        read = fscanf(file,
            "%d %d %lf %lf %u %u %u %u %d %d %d %d %d %d %lf "
            "%d %d %d %d %d %d %d %d %f %f %d %f %f %f %f %f",
            &generatorVersion, &seed, &timeOfDayMinutes, &elapsedGameMinutes,
            &visitedBuildingMask, &completedQuestMask, &visitedParkMask,
            &robbedStoreMask, &money, &foodCount, &weaponCount, &health,
            &questStage, &activeQuest, &distanceTravelled, &vehicleOwned,
            &hasMasterKey, &hasRoofKey, &visitedRoof, &sleptAtHome,
            &homeX, &homeZ, &homeY,
            &crimeWarningTimer, &policeResponseTimer, &policeActive,
            &policeX, &policeZ, &crimeWitnessX, &crimeWitnessZ,
            &crimeWitnessRange) == 31 ? 3 : 0;
    } else if (read == 2 &&
               (saveVersion == 6 || saveVersion == 7 || saveVersion == 8)) {
        read = fscanf(file,
            "%d %d %lf %lf %u %u %u %u %d %d %d %d %d %d %lf "
            "%d %d %d %d %d %d %d %d %f %f %d %f %f %f %f %f %d %d",
            &generatorVersion, &seed, &timeOfDayMinutes, &elapsedGameMinutes,
            &visitedBuildingMask, &completedQuestMask, &visitedParkMask,
            &robbedStoreMask, &money, &foodCount, &weaponCount, &health,
            &questStage, &activeQuest, &distanceTravelled, &vehicleOwned,
            &hasMasterKey, &hasRoofKey, &visitedRoof, &sleptAtHome,
            &homeX, &homeZ, &homeY,
            &crimeWarningTimer, &policeResponseTimer, &policeActive,
            &policeX, &policeZ, &crimeWitnessX, &crimeWitnessZ,
            &crimeWitnessRange, &schoolDayRecord, &schoolClassesAttended) == 33 ?
            3 : 0;
        if (read == 3 && saveVersion >= 7) {
            for (int slot = 0; slot < WORLD_INVENTORY_SLOTS; slot++) {
                if (fscanf(file, "%d %d", &inventoryValues[slot][0],
                           &inventoryValues[slot][1]) != 2) {
                    read = 0;
                    break;
                }
            }
        }
        if (read == 3 && saveVersion == 8) {
            read = fscanf(file, "%u %d %d %lf %f %f %d %d %d %d %d",
                          &vehicleOwnershipMask, &selectedVehicleType,
                          &weatherOverride, &dealerArrivalMinutes,
                          &dealerMeetX, &dealerMeetZ,
                          &dealerTextPending, &dealerArrived,
                          &dealerTextCount, &schoolDaysCompleted,
                          &schoolArrivalDay) == 11 ? 3 : 0;
        }
    } else {
        read = 0;
    }
    const int closed = fclose(file) == 0;
    if (read != 3 || !closed || strcmp(signature, "VOXEL_FRONTIER_WORLD") != 0 ||
        (generatorVersion < 1 || generatorVersion > 7) ||
        !isfinite(timeOfDayMinutes) || !isfinite(elapsedGameMinutes) ||
        !isfinite(distanceTravelled)) {
        return 0;
    }

    WorldGenerateVersion(world, seed, generatorVersion);
    world->timeOfDayMinutes = fmod(timeOfDayMinutes, 24.0 * 60.0);
    if (world->timeOfDayMinutes < 0.0) {
        world->timeOfDayMinutes += 24.0 * 60.0;
    }
    world->elapsedGameMinutes = elapsedGameMinutes > 0.0 ?
                                elapsedGameMinutes : 0.0;
    const unsigned int validBuildingMask =
        world->buildingCount >= 32 ? UINT_MAX :
        (1u << (unsigned int)world->buildingCount) - 1u;
    world->visitedBuildingMask = visitedBuildingMask & validBuildingMask;
    const unsigned int validParkMask =
        world->parkCount >= 32 ? UINT_MAX :
        (1u << (unsigned int)world->parkCount) - 1u;
    world->completedQuestMask = completedQuestMask;
    world->visitedParkMask = visitedParkMask & validParkMask;
    world->money = money < 0 ? 0 : money;
    world->foodCount = foodCount < 0 ? 0 : foodCount;
    world->distanceTravelled = distanceTravelled > 0.0 ? distanceTravelled : 0.0;
    world->vehicleOwned = vehicleOwned != 0;
    world->vehicleOwnershipMask = vehicleOwnershipMask;
    world->selectedVehicleType = selectedVehicleType >= VEHICLE_NONE &&
                                 selectedVehicleType < VEHICLE_TYPE_COUNT ?
                                 selectedVehicleType : VEHICLE_NONE;
    world->weatherOverride = weatherOverride >= WEATHER_CLEAR &&
                             weatherOverride <= WEATHER_RAIN ?
                             weatherOverride : -1;
    world->dealerArrivalMinutes = isfinite(dealerArrivalMinutes) ?
                                 dealerArrivalMinutes : 0.0;
    world->dealerMeetX = dealerMeetX;
    world->dealerMeetZ = dealerMeetZ;
    world->dealerTextPending = dealerTextPending != 0;
    world->dealerArrived = dealerArrived != 0;
    world->dealerTextCount = dealerTextCount < 0 ? 0 : dealerTextCount;
    world->schoolDaysCompleted = schoolDaysCompleted < 0 ? 0 :
                                 schoolDaysCompleted;
    world->schoolArrivalDay = schoolArrivalDay;
    if (world->vehicleOwned) {
        world->vehicleOwnershipMask |= 1u << VEHICLE_COMPACT_CAR;
        if (world->selectedVehicleType == VEHICLE_NONE) {
            world->selectedVehicleType = VEHICLE_COMPACT_CAR;
        }
    }
    world->hasMasterKey = hasMasterKey != 0;
    world->hasRoofKey = hasRoofKey != 0;
    world->robbedStoreMask = robbedStoreMask & validBuildingMask;
    world->weaponCount = weaponCount < 0 ? 0 : weaponCount;
    world->health = health < 0 ? 0 : health > 100 ? 100 : health;
    world->questStage = questStage < 0 ? 0 : questStage;
    world->activeQuest = activeQuest;
    world->visitedRoof = visitedRoof != 0;
    world->sleptAtHome = sleptAtHome != 0;
    if (world->generatorVersion >= 4) {
        world->homeX = homeX;
        world->homeZ = homeZ;
        world->homeY = homeY;
    }
    world->crimeWarningTimer = crimeWarningTimer > 0.0f ? crimeWarningTimer : 0.0f;
    world->policeResponseTimer = policeResponseTimer > 0.0f ? policeResponseTimer : 0.0f;
    world->policeActive = policeActive != 0;
    world->policeX = policeX;
    world->policeZ = policeZ;
    world->crimeWitnessX = crimeWitnessX;
    world->crimeWitnessZ = crimeWitnessZ;
    world->crimeWitnessRange = crimeWitnessRange;
    world->schoolDayRecord = saveVersion >= 6 ? schoolDayRecord :
                             WorldGetSchoolDay(world);
    world->schoolClassesAttended = schoolClassesAttended < 0 ? 0 :
                                   schoolClassesAttended > 4 ? 4 :
                                   schoolClassesAttended;
    if (saveVersion >= 7) {
        for (int slot = 0; slot < WORLD_INVENTORY_SLOTS; slot++) {
            const int item = inventoryValues[slot][0];
            const int count = inventoryValues[slot][1];
            if (item <= ITEM_NONE || item >= ITEM_COUNT ||
                count <= 0 || count > 255) continue;
            world->inventory[slot].item = (WorldItemType)item;
            world->inventory[slot].count = (unsigned char)count;
        }
        world->foodCount = WorldInventoryCount(world, ITEM_FOOD);
        world->weaponCount = WorldInventoryCount(world, ITEM_BAT);
        if (WorldInventoryCount(world, ITEM_ROOF_KEY) > 0) {
            world->hasMasterKey = true;
            world->hasRoofKey = true;
        }
    } else {
        const int legacyFoodCount = world->foodCount;
        const int legacyWeaponCount = world->weaponCount;
        if (legacyWeaponCount > 0) {
            WorldInventoryAdd(world, ITEM_BAT, legacyWeaponCount);
        }
        if (legacyFoodCount > 0) {
            WorldInventoryAdd(world, ITEM_FOOD, legacyFoodCount);
        }
        if (world->hasMasterKey && world->hasRoofKey) {
            WorldInventoryAdd(world, ITEM_ROOF_KEY, 1);
        }
    }
    return 1;
}

static int ReadWorldSaveSeed(const char *path, int *seed)
{
    if (path == NULL || seed == NULL) return 0;

    FILE *file = fopen(path, "r");
    if (file == NULL) return 0;

    char signature[32];
    unsigned int saveVersion = 0;
    int read = fscanf(file, "%31s %u", signature, &saveVersion);
    int generatorVersion = 1;
    if (read == 2 && saveVersion == 1) {
        read = fscanf(file, "%d", seed) == 1 ? 3 : 0;
    } else if (read == 2 && saveVersion >= 2 && saveVersion <= 8) {
        read = fscanf(file, "%d %d", &generatorVersion, seed) == 2 ? 3 : 0;
    } else {
        read = 0;
    }

    const int closed = fclose(file) == 0;
    return read == 3 && closed &&
           strcmp(signature, "VOXEL_FRONTIER_WORLD") == 0 &&
           generatorVersion >= 1 && generatorVersion <= 7;
}

int WorldDeleteSaved(const char *directoryPath, const char *latestPath, int seed,
                     int *deletedLatest)
{
    if (directoryPath == NULL) return 0;
    if (deletedLatest != NULL) *deletedLatest = 0;

    char worldPath[1024];
    const int pathLength = snprintf(worldPath, sizeof(worldPath),
                                    "%s/world-%d.vxl", directoryPath, seed);
    if (pathLength < 0 || (size_t)pathLength >= sizeof(worldPath) ||
        remove(worldPath) != 0) {
        return 0;
    }

    if (latestPath != NULL) {
        int latestSeed = 0;
        if (ReadWorldSaveSeed(latestPath, &latestSeed) && latestSeed == seed) {
            if (remove(latestPath) != 0) {
                if (deletedLatest != NULL) *deletedLatest = -1;
                return 0;
            }
            if (deletedLatest != NULL) *deletedLatest = 1;
        }
    }

    return 1;
}

int WorldGetWidth(const World *world)
{
    return world == NULL ? 0 : world->chunksX * CHUNK_SIZE;
}

int WorldGetDepth(const World *world)
{
    return world == NULL ? 0 : world->chunksZ * CHUNK_SIZE;
}

int WorldGetChunkCount(const World *world)
{
    return world == NULL ? 0 : world->chunksX * world->chunksZ;
}

int WorldGetPedestrianCount(const World *world)
{
    if (world == NULL || world->generatorVersion < 4) return 0;
    return world->generatorVersion >= 7 ? WORLD_PEDESTRIAN_COUNT :
           world->generatorVersion >= 5 ? WORLD_V6_PEDESTRIAN_COUNT :
                                          WORLD_V4_PEDESTRIAN_COUNT;
}

int WorldGetTrafficCount(const World *world)
{
    if (world == NULL || world->generatorVersion < 4) return 0;
    return world->generatorVersion >= 7 ? WORLD_TRAFFIC_COUNT :
           world->generatorVersion >= 5 ? WORLD_V6_TRAFFIC_COUNT :
                                          WORLD_V4_TRAFFIC_COUNT;
}

bool WorldIsDoorClosed(const World *world, int x, int z)
{
    if (world == NULL || world->generatorVersion < 4 || world->hasMasterKey) {
        return false;
    }

    const int hour = (int)(world->timeOfDayMinutes / 60.0);
    for (int index = 0; index < world->buildingCount; index++) {
        const WorldBuilding *building = &world->buildings[index];
        const int center = building->size / 2;
        int doorX = building->originX + center;
        int doorZ = building->originZ + center;
        if (building->doorSide == 0) doorZ = building->originZ;
        else if (building->doorSide == 1) {
            doorZ = building->originZ + building->size - 1;
        } else if (building->doorSide == 2) {
            doorX = building->originX;
        } else {
            doorX = building->originX + building->size - 1;
        }
        if (x != doorX || z != doorZ || building->kind == BUILDING_HOME) continue;
        return hour < 6 || hour >= building->closeHour;
    }
    return false;
}

int WorldGetGroundHeight(const World *world, int x, int z, float currentY)
{
    const int surface = WorldGetSurfaceHeight(world, x, z);
    if (surface < 0) return -1;
    int ground = surface + 1;
    const int maximumBlockY = (int)floorf(currentY + 1.25f);
    for (int y = 0; y <= maximumBlockY && y < WORLD_HEIGHT; y++) {
        const BlockType type = WorldGetBlock(world, x, y, z);
        if ((type == BLOCK_STAIRS || type == BLOCK_CONCRETE ||
             type == BLOCK_BED || type == BLOCK_ELEVATOR) &&
            y + 1 > ground && y + 1 <= currentY + 1.25f) {
            ground = y + 1;
        }
    }
    return ground;
}

static int CompareSeeds(const void *left, const void *right)
{
    const int a = *(const int *)left;
    const int b = *(const int *)right;
    return (a > b) - (a < b);
}

int WorldListSavedSeeds(const char *directoryPath, int *seeds, size_t capacity)
{
    if (directoryPath == NULL || seeds == NULL || capacity == 0) return 0;

    DIR *directory = opendir(directoryPath);
    if (directory == NULL) return 0;

    size_t count = 0;
    struct dirent *entry;
    while ((entry = readdir(directory)) != NULL && count < capacity) {
        if (strncmp(entry->d_name, "world-", 6) != 0) continue;

        char *end = NULL;
        const long seed = strtol(entry->d_name + 6, &end, 10);
        if (end == entry->d_name + 6 || seed < INT_MIN || seed > INT_MAX ||
            strcmp(end, ".vxl") != 0) {
            continue;
        }

        seeds[count++] = (int)seed;
    }

    closedir(directory);
    qsort(seeds, count, sizeof(*seeds), CompareSeeds);
    return (int)count;
}

int WorldGetSurfaceHeight(const World *world, int worldX, int worldZ)
{
    const Chunk *chunk = GetChunk(world, worldX, worldZ);
    if (chunk == NULL) return -1;

    return chunk->surfaceHeights[worldZ - chunk->originZ][worldX - chunk->originX];
}

int WorldGetColumnHeight(const World *world, int worldX, int worldZ)
{
    const Chunk *chunk = GetChunk(world, worldX, worldZ);
    if (chunk == NULL) return -1;

    return chunk->columnHeights[worldZ - chunk->originZ][worldX - chunk->originX];
}

BlockType WorldGetBlock(const World *world, int worldX, int worldY, int worldZ)
{
    const Chunk *chunk = GetChunk(world, worldX, worldZ);
    if (chunk == NULL || worldY < 0 || worldY >= WORLD_HEIGHT) return BLOCK_AIR;

    return (BlockType)chunk->blocks[worldZ - chunk->originZ][worldY]
                                    [worldX - chunk->originX];
}
