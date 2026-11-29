#ifndef WORLD_H
#define WORLD_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define CHUNK_SIZE 16
#define WORLD_CHUNKS_X 48
#define WORLD_CHUNKS_Z 48
#define WORLD_WIDTH (CHUNK_SIZE * WORLD_CHUNKS_X)
#define WORLD_DEPTH (CHUNK_SIZE * WORLD_CHUNKS_Z)
#define WORLD_HEIGHT 96
#define WORLD_CHUNK_COUNT (WORLD_CHUNKS_X * WORLD_CHUNKS_Z)
#define WORLD_LEGACY_CHUNKS_X 4
#define WORLD_LEGACY_CHUNKS_Z 4
#define WORLD_V2_CHUNKS_X 8
#define WORLD_V2_CHUNKS_Z 8
#define WORLD_PREVIOUS_CITY_CHUNKS_X 12
#define WORLD_PREVIOUS_CITY_CHUNKS_Z 12
#define WORLD_V6_CHUNKS_X 16
#define WORLD_V6_CHUNKS_Z 16
#define WORLD_V7_CHUNKS_X 18
#define WORLD_V7_CHUNKS_Z 18
#define WORLD_V9_CHUNKS_X 24
#define WORLD_V9_CHUNKS_Z 24
#define WORLD_MAX_BUILDINGS 48
#define WORLD_REGIONAL_TOWN_COUNT 9
#define WORLD_MAX_PARKS 4
#define WORLD_V4_PEDESTRIAN_COUNT 12
#define WORLD_V4_TRAFFIC_COUNT 8
#define WORLD_V6_PEDESTRIAN_COUNT 20
#define WORLD_V6_TRAFFIC_COUNT 12
#define WORLD_PEDESTRIAN_COUNT 48
#define WORLD_TRAFFIC_COUNT 32
#define WORLD_INVENTORY_SLOTS 10
#define CITY_START 32
#define CITY_END 224
#define WORLD_V7_CITY_END 256
#define PREVIOUS_CITY_START 24
#define PREVIOUS_CITY_END 168

typedef enum BlockType {
    BLOCK_AIR = 0,
    BLOCK_GRASS,
    BLOCK_DIRT,
    BLOCK_STONE,
    BLOCK_WOOD,
    BLOCK_PLANK,
    BLOCK_GLASS,
    BLOCK_FURNITURE,
    BLOCK_ASPHALT,
    BLOCK_SIDEWALK,
    BLOCK_CROSSWALK,
    BLOCK_CONCRETE,
    BLOCK_BRICK,
    BLOCK_METAL,
    BLOCK_TREE,
    BLOCK_LEAF,
    BLOCK_BENCH,
    BLOCK_STAIRS,
    BLOCK_ELEVATOR,
    BLOCK_DOOR,
    BLOCK_REGISTER,
    BLOCK_BED,
    BLOCK_BARRIER,
    BLOCK_WATER,
    BLOCK_TYPE_COUNT
} BlockType;

typedef struct Chunk {
    int originX;
    int originZ;
    uint8_t surfaceHeights[CHUNK_SIZE][CHUNK_SIZE];
    uint8_t columnHeights[CHUNK_SIZE][CHUNK_SIZE];
    uint8_t blocks[CHUNK_SIZE][WORLD_HEIGHT][CHUNK_SIZE];
} Chunk;

typedef enum WorldBuildingKind {
    BUILDING_OFFICE,
    BUILDING_SKYSCRAPER,
    BUILDING_FOOD_SHOP,
    BUILDING_VEHICLE_DEALERSHIP,
    BUILDING_WEAPON_SHOP,
    BUILDING_SKETCHY_DEALER,
    BUILDING_GENERAL_STORE,
    BUILDING_HOME,
    BUILDING_SCHOOL
} WorldBuildingKind;

typedef struct WorldBuilding {
    int originX;
    int originZ;
    int size;
    int baseHeight;
    int stories;
    WorldBuildingKind kind;
    BlockType material;
    unsigned char doorSide;
    unsigned char closeHour;
    bool roofAccessible;
} WorldBuilding;

typedef struct WorldPark {
    int originX;
    int originZ;
    int size;
} WorldPark;

typedef struct WorldPedestrian {
    float x;
    float z;
    float progress;
    float speed;
    unsigned char lane;
    bool horizontal;
    int health;
    float downTimer;
} WorldPedestrian;

typedef struct WorldTrafficCar {
    float x;
    float z;
    float progress;
    float speed;
    unsigned char lane;
    unsigned char color;
    bool horizontal;
} WorldTrafficCar;

typedef enum WorldWeather {
    WEATHER_CLEAR,
    WEATHER_CLOUDY,
    WEATHER_RAIN
} WorldWeather;

typedef enum WorldItemType {
    ITEM_NONE,
    ITEM_FOOD,
    ITEM_BAT,
    ITEM_ROOF_KEY,
    ITEM_VAPE_MILD,
    ITEM_VAPE_MEDIUM,
    ITEM_VAPE_STRONG,
    ITEM_MEDKIT,
    ITEM_KNUCKLEBUSTERS,
    ITEM_WHITE_POWDER,
    ITEM_PIPE_WRENCH,
    ITEM_POCKET_KNIFE,
    ITEM_COUNT
} WorldItemType;

typedef enum WorldVehicleType {
    VEHICLE_NONE,
    VEHICLE_COMPACT_CAR,
    VEHICLE_SEDAN,
    VEHICLE_SPORTS_CAR,
    VEHICLE_LUXURY_CAR,
    VEHICLE_BASIC_SCOOTER,
    VEHICLE_CITY_SCOOTER,
    VEHICLE_PRO_SCOOTER,
    VEHICLE_BASIC_SKATEBOARD,
    VEHICLE_STREET_SKATEBOARD,
    VEHICLE_PRO_SKATEBOARD,
    VEHICLE_TYPE_COUNT
} WorldVehicleType;

typedef struct WorldInventorySlot {
    WorldItemType item;
    unsigned char count;
} WorldInventorySlot;

typedef struct World {
    int seed;
    int generatorVersion;
    int chunksX;
    int chunksZ;
    double timeOfDayMinutes;
    double elapsedGameMinutes;
    uint32_t visitedBuildingMask;
    uint32_t completedQuestMask;
    uint32_t visitedParkMask;
    uint32_t robbedStoreMask;
    uint32_t regionalRobbedMask;
    uint16_t visitedTownMask;
    double distanceTravelled;
    int money;
    int foodCount;
    int weaponCount;
    WorldInventorySlot inventory[WORLD_INVENTORY_SLOTS];
    int health;
    int questStage;
    int activeQuest;
    bool vehicleOwned;
    uint32_t vehicleOwnershipMask;
    int selectedVehicleType;
    bool hasMasterKey;
    bool hasRoofKey;
    bool visitedRoof;
    bool sleptAtHome;
    int homeX;
    int homeZ;
    int homeY;
    int schoolDayRecord;
    int schoolClassesAttended;
    int schoolDaysCompleted;
    int schoolArrivalDay;
    double dealerArrivalMinutes;
    float dealerMeetX;
    float dealerMeetZ;
    bool dealerTextPending;
    bool dealerArrived;
    int dealerTextCount;
    double hallucinationUntilMinutes;
    int hallucinationTier;
    float questCooldownRemaining;
    int weatherOverride;
    float crimeWarningTimer;
    float policeResponseTimer;
    float policeChaseTimer;
    bool policeActive;
    float policeX;
    float policeZ;
    float crimeWitnessX;
    float crimeWitnessZ;
    float crimeWitnessRange;
    float playerX;
    float playerY;
    float playerZ;
    float playerYaw;
    bool playerPositionValid;
    int buildingCount;
    WorldBuilding buildings[WORLD_MAX_BUILDINGS];
    int parkCount;
    WorldPark parks[WORLD_MAX_PARKS];
    WorldPedestrian pedestrians[WORLD_PEDESTRIAN_COUNT];
    WorldTrafficCar traffic[WORLD_TRAFFIC_COUNT];
    Chunk chunks[WORLD_CHUNK_COUNT];
} World;

void WorldGenerate(World *world, int seed);
void WorldUpdateActors(World *world, float deltaTime);
bool WorldIsDoorClosed(const World *world, int x, int z);
bool WorldIsPlayerOnAccessibleRoof(const World *world, int buildingIndex,
                                   float x, float y, float z);
int WorldGetGroundHeight(const World *world, int x, int z, float currentY);
int WorldGetRegionalTownCount(const World *world);
bool WorldGetRegionalTownPosition(const World *world, int town,
                                  int *x, int *z);
bool WorldIsOnRiverBridge(const World *world, float x, float z);
void WorldAdvanceTime(World *world, float realSeconds);
WorldWeather WorldGetWeather(const World *world);
int WorldGetSchoolDay(const World *world);
int WorldGetSchoolClass(const World *world);
bool WorldIsSchoolDay(const World *world);
bool WorldTeacherIsLooking(const World *world);
int WorldWeaponCount(const World *world);
bool WorldInventoryAdd(World *world, WorldItemType item, int count);
bool WorldInventoryRemove(World *world, WorldItemType item, int count);
int WorldInventoryCount(const World *world, WorldItemType item);
int WorldSave(const World *world, const char *path);
int WorldLoad(World *world, const char *path);
int WorldListSavedSeeds(const char *directoryPath, int *seeds, size_t capacity);
int WorldDeleteSaved(const char *directoryPath, const char *latestPath, int seed,
                     int *deletedLatest);
int WorldGetWidth(const World *world);
int WorldGetDepth(const World *world);
int WorldGetChunkCount(const World *world);
int WorldGetPedestrianCount(const World *world);
int WorldGetTrafficCount(const World *world);
int WorldGetSurfaceHeight(const World *world, int worldX, int worldZ);
int WorldGetColumnHeight(const World *world, int worldX, int worldZ);
BlockType WorldGetBlock(const World *world, int worldX, int worldY, int worldZ);

#endif
