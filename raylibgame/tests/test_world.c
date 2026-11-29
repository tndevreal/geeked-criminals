#include "world.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void)
{
    static World first;
    static World repeated;
    static World different;
    static World loaded;
    static World legacy;
    static World legacyRepeated;
    const int seed = 120394;

    WorldGenerate(&first, seed);
    WorldGenerate(&repeated, seed);
    WorldGenerate(&different, seed + 1);

    assert(first.seed == seed);
    assert(WORLD_CHUNK_COUNT == WORLD_CHUNKS_X * WORLD_CHUNKS_Z);
    assert(WorldGetWidth(&first) == 768);
    assert(WorldGetDepth(&first) == 768);
    assert(first.generatorVersion == 11);
    assert(first.money == 100);
    assert(first.schoolArrivalDay == -1);
    assert(first.health == 100);
    assert(first.buildingCount == 41);
    assert(first.parkCount == 4);
    assert(WorldGetPedestrianCount(&first) == 48);
    assert(WorldGetTrafficCount(&first) == 32);
    assert(first.homeX > 0 && first.homeY > 0 && first.homeZ > 0);
    assert(WorldIsSchoolDay(&first));
    assert(WorldGetSchoolClass(&first) == 0);
    assert(WorldTeacherIsLooking(&first));
    first.elapsedGameMinutes = 8.0;
    assert(!WorldTeacherIsLooking(&first));
    first.elapsedGameMinutes = 0.0;
    int schoolFound = 0;
    int homeFound = 0;
    int dealerFound = 0;
    for (int index = 0; index < first.buildingCount; index++) {
        const WorldBuilding *candidate = &first.buildings[index];
        if (candidate->kind == BUILDING_FOOD_SHOP ||
            candidate->kind == BUILDING_VEHICLE_DEALERSHIP ||
            candidate->kind == BUILDING_WEAPON_SHOP ||
            candidate->kind == BUILDING_GENERAL_STORE ||
            candidate->kind == BUILDING_SKETCHY_DEALER) {
            assert(candidate->stories == 1);
        }
        if (candidate->kind == BUILDING_SCHOOL) schoolFound++;
        if (candidate->kind == BUILDING_HOME) {
            homeFound++;
            assert(candidate->stories == 1);
            assert(candidate->size <= 12);
        }
        if (candidate->kind == BUILDING_SKETCHY_DEALER) dealerFound++;
        if (candidate->stories > 1) {
            assert(WorldGetBlock(&first, candidate->originX + candidate->size / 2,
                candidate->baseHeight + 4, candidate->originZ) != BLOCK_AIR);
        }
        if (candidate->kind == BUILDING_SKYSCRAPER) {
            const int roofY = candidate->baseHeight + candidate->stories * 4;
            assert(candidate->roofAccessible);
            assert(WorldGetBlock(&first, candidate->originX + 2, roofY,
                                 candidate->originZ + 2) == BLOCK_AIR);
            assert(WorldGetBlock(&first, candidate->originX + 5, roofY,
                                 candidate->originZ + 2) == BLOCK_STAIRS);
            assert(WorldGetBlock(&first, candidate->originX + 5, roofY + 1,
                                 candidate->originZ + 2) == BLOCK_DOOR);
            first.hasRoofKey = false;
            first.hasMasterKey = false;
            assert(WorldIsDoorClosed(&first, candidate->originX + 5,
                                     candidate->originZ + 2));
            first.hasRoofKey = true;
            first.hasMasterKey = true;
            assert(!WorldIsDoorClosed(&first, candidate->originX + 5,
                                      candidate->originZ + 2));
            assert(!WorldIsPlayerOnAccessibleRoof(&first, index,
                (float)candidate->originX + 6.5f, (float)roofY - 3.0f,
                (float)candidate->originZ + 6.5f));
            assert(WorldIsPlayerOnAccessibleRoof(&first, index,
                (float)candidate->originX + 6.5f, (float)roofY + 1.0f,
                (float)candidate->originZ + 6.5f));
            assert(!WorldIsPlayerOnAccessibleRoof(&first, index,
                (float)candidate->originX + 5.5f, (float)roofY + 1.0f,
                (float)candidate->originZ + 2.5f));
            first.hasRoofKey = false;
            first.hasMasterKey = false;
        }
    }
    assert(schoolFound == 1);
    assert(homeFound == 1);
    assert(dealerFound == 1);
    assert(first.traffic[0].x >= CITY_START &&
           first.traffic[0].x < WORLD_V7_CITY_END);
    int riverTiles = 0;
    int highwayTiles = 0;
    for (int z = 0; z < WorldGetDepth(&first); z++) {
        for (int x = 0; x < WorldGetWidth(&first); x++) {
            const BlockType surface = WorldGetBlock(&first,
                x, WorldGetSurfaceHeight(&first, x, z), z);
            if (WorldGetBlock(&first, x, 5, z) == BLOCK_WATER) riverTiles++;
            if ((surface == BLOCK_ASPHALT || surface == BLOCK_CROSSWALK ||
                 surface == BLOCK_SIDEWALK) &&
                ((x >= 271 && x <= 281) || (z >= 287 && z <= 297))) {
                highwayTiles++;
            }
        }
    }
    assert(riverTiles > 18000);
    assert(highwayTiles > 8000);
    const int riverX = 400;
    const int riverCenterZ = (int)lroundf(70.0f + (float)(riverX - 256) +
        sinf((float)riverX * 0.02f) * 9.0f);
    const int riverSurface = WorldGetSurfaceHeight(&first, riverX,
                                                   riverCenterZ);
    assert(riverSurface == 1);
    assert(WorldGetBlock(&first, riverX, 5, riverCenterZ) == BLOCK_WATER);
    assert(WorldGetBlock(&first, riverX, 2, riverCenterZ) == BLOCK_WATER);
    assert(WorldGetBlock(&first, riverX, 1, riverCenterZ) == BLOCK_STONE);
    for (int offset = -20; offset <= 20; offset++) {
        assert(WorldGetBlock(&first, riverX, 5,
                             riverCenterZ + offset) == BLOCK_WATER);
    }
    int regionalStores = 0;
    for (int index = 32; index < first.buildingCount; index++) {
        const WorldBuildingKind kind = first.buildings[index].kind;
        if (kind == BUILDING_FOOD_SHOP || kind == BUILDING_GENERAL_STORE) {
            regionalStores++;
        }
    }
    assert(regionalStores == WORLD_REGIONAL_TOWN_COUNT);
    assert(WorldGetRegionalTownCount(&first) == WORLD_REGIONAL_TOWN_COUNT);
    assert(WorldIsOnRiverBridge(&first, 384.0f, (float)riverCenterZ));
    assert(WorldGetBlock(&first, 384, 6, riverCenterZ) == BLOCK_ASPHALT);
    const int tunnelFloor = WorldGetSurfaceHeight(&first, 315, 292);
    assert(WorldGetBlock(&first, 315, tunnelFloor, 292) == BLOCK_ASPHALT);
    assert(WorldGetBlock(&first, 315, tunnelFloor + 3, 292) == BLOCK_AIR);
    assert(WorldGetBlock(&first, 315, tunnelFloor + 5, 292) == BLOCK_STONE);
    const int farTunnelFloor = WorldGetSurfaceHeight(&first, 560, 520);
    assert(WorldGetBlock(&first, 560, farTunnelFloor + 3, 520) == BLOCK_AIR);
    assert(WorldGetBlock(&first, 560, farTunnelFloor + 5, 520) == BLOCK_STONE);
    const int townFloor = WorldGetSurfaceHeight(&first, 310, 310);
    assert(WorldGetBlock(&first, 310, townFloor + 4, 310) == BLOCK_PLANK);
    for (int chunkZ = 0; chunkZ < WORLD_CHUNKS_Z; chunkZ++) {
        for (int chunkX = 0; chunkX < WORLD_CHUNKS_X; chunkX++) {
            const Chunk *chunk = &first.chunks[chunkZ * WORLD_CHUNKS_X + chunkX];
            assert(chunk->originX == chunkX * CHUNK_SIZE);
            assert(chunk->originZ == chunkZ * CHUNK_SIZE);
        }
    }

    int differentSeedColumns = 0;
    for (int z = 0; z < WORLD_DEPTH; z++) {
        for (int x = 0; x < WORLD_WIDTH; x++) {
            const int height = WorldGetSurfaceHeight(&first, x, z);
            const int riverCenter = (int)lroundf(70.0f +
                (float)(x - 256) * (x >= 256) +
                sinf((float)x * 0.02f) * 9.0f);
            const bool inRegionalRiver = x >= 256 &&
                                         abs(z - riverCenter) <= 20;
            assert(height >= (inRegionalRiver ? 1 : 3) &&
                   height < WORLD_HEIGHT);
            assert(WorldGetSurfaceHeight(&repeated, x, z) == height);
            if (WorldGetSurfaceHeight(&different, x, z) != height) {
                differentSeedColumns++;
            }

            const BlockType surface = WorldGetBlock(&first, x, height, z);
            assert(surface != BLOCK_AIR);
            for (int y = 0; y <= height; y++) {
                assert(WorldGetBlock(&first, x, y, z) != BLOCK_AIR);
            }
            assert(WorldGetColumnHeight(&first, x, z) >= height);
        }
    }

    assert(differentSeedColumns > 0);
    assert(WorldGetSurfaceHeight(&first, -1, 0) == -1);
    assert(WorldGetSurfaceHeight(&first, WORLD_WIDTH, 0) == -1);
    assert(WorldGetBlock(&first, 0, -1, 0) == BLOCK_AIR);
    assert(!WorldIsPlayerOnAccessibleRoof(&first, first.buildingCount,
                                            0.0f, 0.0f, 0.0f));
    assert(WorldGetBlock(&first, 0, WORLD_HEIGHT, 0) == BLOCK_AIR);
    assert(WorldGetSurfaceHeight(&first, CITY_START + 4, CITY_START + 4) == 5);
    assert(WorldGetSurfaceHeight(&first, CITY_START + 2, CITY_START + 2) == 5);
    assert(WorldGetBlock(&first, CITY_START + 2, 5, CITY_START + 2) ==
           BLOCK_CROSSWALK);
    assert(WorldGetBlock(&first, CITY_START + 1, 5, CITY_START + 16) ==
           BLOCK_ASPHALT);
    assert(WorldGetBlock(&first, CITY_START + 9, 5, CITY_START + 16) ==
           BLOCK_SIDEWALK);

    const WorldBuilding *building = NULL;
    for (int index = 0; index < first.buildingCount; index++) {
        if (first.buildings[index].kind == BUILDING_SKYSCRAPER) {
            building = &first.buildings[index];
            break;
        }
    }
    assert(building != NULL);
    assert(building->kind == BUILDING_SKYSCRAPER);
    assert(building->stories >= 8);
    assert(WorldGetSurfaceHeight(&first, building->originX + 5,
                                 building->originZ + 5) == building->baseHeight);
    assert(WorldGetBlock(&first, building->originX + 5, building->baseHeight,
                         building->originZ + 5) == BLOCK_CONCRETE);
    assert(WorldGetBlock(&first, building->originX + 5,
                         building->baseHeight + building->stories * 4,
                         building->originZ + 5) == BLOCK_CONCRETE);
    int entranceFound = 0;
    for (int side = 0; side < 4; side++) {
        int doorX = building->originX + building->size / 2;
        int doorZ = building->originZ + building->size / 2;
        if (side == 0) doorZ = building->originZ;
        if (side == 1) doorZ = building->originZ + building->size - 1;
        if (side == 2) doorX = building->originX;
        if (side == 3) doorX = building->originX + building->size - 1;
        if (WorldGetBlock(&first, doorX, building->baseHeight + 1, doorZ) ==
                BLOCK_DOOR &&
            WorldGetBlock(&first, doorX, building->baseHeight + 2, doorZ) ==
                BLOCK_DOOR) {
            entranceFound = 1;
        }
    }
    assert(entranceFound);
    int furnitureFound = 0;
    for (int z = building->originZ + 1; z < building->originZ + building->size - 1; z++) {
        for (int x = building->originX + 1; x < building->originX + building->size - 1; x++) {
            if (WorldGetBlock(&first, x, building->baseHeight + 1, z) ==
                BLOCK_FURNITURE) {
                furnitureFound = 1;
            }
        }
    }
    assert(furnitureFound);
    int elevatorFound = 0;
    int stairsFound = 0;
    for (int y = building->baseHeight + 1;
         y < building->baseHeight + building->stories * 4; y++) {
        for (int z = building->originZ + 1; z < building->originZ + building->size - 1; z++) {
            for (int x = building->originX + 1; x < building->originX + building->size - 1; x++) {
                const BlockType block = WorldGetBlock(&first, x, y, z);
                if (block == BLOCK_ELEVATOR) elevatorFound = 1;
                if (block == BLOCK_STAIRS) stairsFound = 1;
            }
        }
    }
    assert(elevatorFound);
    assert(stairsFound);
    assert(WorldGetGroundHeight(&first, building->originX + 2,
                               building->originZ + 2,
                               (float)building->baseHeight + 1.0f) >=
           building->baseHeight + 1);
    const int elevatorX = building->originX + building->size / 2;
    const int elevatorZ = building->originZ + building->size / 2;
    assert(WorldGetBlock(&first, elevatorX, building->baseHeight + 5,
                         elevatorZ) == BLOCK_ELEVATOR);
    assert(WorldGetGroundHeight(&first, elevatorX, elevatorZ,
                                (float)building->baseHeight + 6.0f) ==
           building->baseHeight + 6);
    first.timeOfDayMinutes = first.buildings[0].closeHour * 60.0;
    assert(WorldIsDoorClosed(&first, first.buildings[0].originX +
                             first.buildings[0].size / 2,
                             first.buildings[0].originZ));
    first.hasMasterKey = true;
    assert(!WorldIsDoorClosed(&first, first.buildings[0].originX +
                              first.buildings[0].size / 2,
                              first.buildings[0].originZ));
    first.hasMasterKey = false;

    assert(WorldGetBlock(&first, first.parks[0].originX + 3, 6,
                         first.parks[0].originZ + 3) == BLOCK_TREE);
    assert(WorldGetBlock(&first, first.parks[0].originX + 9, 6,
                         first.parks[0].originZ + 9) == BLOCK_BENCH);
    const float previousCarX = first.traffic[0].x;
    WorldUpdateActors(&first, 1.0f);
    assert(first.traffic[0].x != previousCarX);

    const double startingTime = first.timeOfDayMinutes;
    const WorldWeather startingWeather = WorldGetWeather(&first);
    WorldAdvanceTime(&first, 1.0f);
    assert(first.timeOfDayMinutes == startingTime + 1.0);
    first.questCooldownRemaining = 2.0f;
    WorldAdvanceTime(&first, 1.0f);
    assert(first.questCooldownRemaining == 1.0f);
    WorldAdvanceTime(&first, 179.0f);
    assert(WorldGetWeather(&first) != startingWeather);

    const char *savePath = "build/test-world-save.vxl";
    first.visitedBuildingMask = 5u;
    first.completedQuestMask = 9u;
    first.visitedParkMask = 1u;
    first.money = 645;
    first.foodCount = 2;
    first.weaponCount = 3;
    assert(WorldInventoryAdd(&first, ITEM_FOOD, 2));
    assert(WorldInventoryAdd(&first, ITEM_BAT, 3));
    assert(WorldInventoryAdd(&first, ITEM_VAPE_STRONG, 1));
    assert(WorldInventoryAdd(&first, ITEM_MEDKIT, 2));
    assert(WorldInventoryAdd(&first, ITEM_KNUCKLEBUSTERS, 1));
    assert(WorldInventoryAdd(&first, ITEM_WHITE_POWDER, 1));
    assert(WorldInventoryAdd(&first, ITEM_PIPE_WRENCH, 1));
    assert(WorldInventoryAdd(&first, ITEM_POCKET_KNIFE, 1));
    assert(WorldInventoryAdd(&first, ITEM_ROOF_KEY, 1));
    assert(WorldWeaponCount(&first) == 6);
    first.health = 60;
    first.distanceTravelled = 123.5;
    first.vehicleOwned = true;
    first.hasMasterKey = true;
    first.hasRoofKey = true;
    first.visitedRoof = true;
    first.sleptAtHome = true;
    first.activeQuest = 4;
    first.questStage = 5;
    first.robbedStoreMask = 7u;
    first.crimeWarningTimer = 2.25f;
    first.policeResponseTimer = 6.5f;
    first.policeChaseTimer = 17.25f;
    first.policeActive = true;
    first.policeX = 44.5f;
    first.policeZ = 91.25f;
    first.crimeWitnessX = 55.5f;
    first.crimeWitnessZ = 72.25f;
    first.crimeWitnessRange = 34.0f;
    first.schoolDayRecord = 6;
    first.schoolClassesAttended = 3;
    first.schoolDaysCompleted = 2;
    first.schoolArrivalDay = 8;
    first.vehicleOwnershipMask = (1u << VEHICLE_COMPACT_CAR) |
                                 (1u << VEHICLE_PRO_SKATEBOARD);
    first.selectedVehicleType = VEHICLE_PRO_SKATEBOARD;
    first.dealerTextPending = true;
    first.dealerMeetX = 77.5f;
    first.dealerMeetZ = 123.25f;
    first.dealerArrivalMinutes = first.elapsedGameMinutes + 60.0;
    first.dealerTextCount = 4;
    first.weatherOverride = WEATHER_RAIN;
    first.playerPositionValid = true;
    first.playerX = 44.25f;
    first.playerY = 3.0f;
    first.playerZ = 91.75f;
    first.playerYaw = 1.25f;
    first.hallucinationUntilMinutes = 6789.5;
    first.hallucinationTier = 2;
    first.questCooldownRemaining = 23.5f;
    first.regionalRobbedMask = 0x15u;
    first.visitedTownMask = 0x12u;
    assert(WorldSave(&first, savePath));
    assert(WorldLoad(&loaded, savePath));
    assert(loaded.seed == first.seed);
    assert(loaded.generatorVersion == 11);
    assert(loaded.playerPositionValid);
    assert(loaded.playerX == first.playerX && loaded.playerY == first.playerY);
    assert(loaded.playerZ == first.playerZ && loaded.playerYaw == first.playerYaw);
    assert(loaded.hallucinationUntilMinutes == first.hallucinationUntilMinutes);
    assert(loaded.hallucinationTier == first.hallucinationTier);
    assert(loaded.questCooldownRemaining == first.questCooldownRemaining);
    assert(loaded.regionalRobbedMask == first.regionalRobbedMask);
    assert(loaded.visitedTownMask == first.visitedTownMask);
    assert(loaded.visitedBuildingMask == first.visitedBuildingMask);
    assert(loaded.completedQuestMask == first.completedQuestMask);
    assert(loaded.visitedParkMask == first.visitedParkMask);
    assert(loaded.money == first.money);
    assert(loaded.foodCount == first.foodCount);
    assert(loaded.weaponCount == first.weaponCount);
    assert(loaded.weaponCount == WorldWeaponCount(&loaded));
    assert(loaded.health == first.health);
    assert(loaded.distanceTravelled == first.distanceTravelled);
    assert(loaded.vehicleOwned == first.vehicleOwned);
    assert(loaded.hasMasterKey && loaded.hasRoofKey);
    assert(loaded.visitedRoof && loaded.sleptAtHome);
    assert(loaded.activeQuest == first.activeQuest);
    assert(loaded.questStage == first.questStage);
    assert(loaded.robbedStoreMask == first.robbedStoreMask);
    assert(loaded.crimeWarningTimer == first.crimeWarningTimer);
    assert(loaded.policeResponseTimer == first.policeResponseTimer);
    assert(loaded.policeChaseTimer == first.policeChaseTimer);
    assert(loaded.policeActive == first.policeActive);
    assert(loaded.policeX == first.policeX && loaded.policeZ == first.policeZ);
    assert(loaded.crimeWitnessX == first.crimeWitnessX &&
           loaded.crimeWitnessZ == first.crimeWitnessZ);
    assert(loaded.crimeWitnessRange == first.crimeWitnessRange);
    assert(loaded.schoolDayRecord == first.schoolDayRecord);
    assert(loaded.schoolClassesAttended == first.schoolClassesAttended);
    assert(loaded.schoolDaysCompleted == first.schoolDaysCompleted);
    assert(loaded.schoolArrivalDay == first.schoolArrivalDay);
    assert(loaded.vehicleOwnershipMask == first.vehicleOwnershipMask);
    assert(loaded.selectedVehicleType == first.selectedVehicleType);
    assert(loaded.dealerTextPending);
    assert(loaded.dealerMeetX == first.dealerMeetX);
    assert(loaded.dealerMeetZ == first.dealerMeetZ);
    assert(loaded.dealerArrivalMinutes == first.dealerArrivalMinutes);
    assert(loaded.dealerTextCount == first.dealerTextCount);
    assert(WorldGetWeather(&loaded) == WEATHER_RAIN);
    assert(WorldInventoryCount(&loaded, ITEM_FOOD) == 2);
    assert(WorldInventoryCount(&loaded, ITEM_BAT) == 3);
    assert(WorldInventoryCount(&loaded, ITEM_VAPE_STRONG) == 1);
    assert(WorldInventoryCount(&loaded, ITEM_MEDKIT) == 2);
    assert(WorldInventoryCount(&loaded, ITEM_KNUCKLEBUSTERS) == 1);
    assert(WorldInventoryCount(&loaded, ITEM_WHITE_POWDER) == 1);
    assert(WorldInventoryCount(&loaded, ITEM_PIPE_WRENCH) == 1);
    assert(WorldInventoryCount(&loaded, ITEM_POCKET_KNIFE) == 1);
    assert(WorldInventoryCount(&loaded, ITEM_ROOF_KEY) == 1);
    assert(loaded.homeX == first.homeX && loaded.homeY == first.homeY &&
           loaded.homeZ == first.homeZ);
    assert(loaded.timeOfDayMinutes == first.timeOfDayMinutes);
    for (int z = 0; z < WORLD_DEPTH; z++) {
        for (int x = 0; x < WORLD_WIDTH; x++) {
            assert(WorldGetSurfaceHeight(&loaded, x, z) ==
                   WorldGetSurfaceHeight(&first, x, z));
        }
    }
    first.generatorVersion = 9;
    assert(WorldSave(&first, savePath));
    assert(WorldLoad(&loaded, savePath));
    assert(loaded.generatorVersion == 9);
    assert(WorldGetWidth(&loaded) == 384);
    assert(WorldGetDepth(&loaded) == 384);
    first.generatorVersion = 11;
    assert(remove(savePath) == 0);

    const char *legacyPath = "build/test-legacy-world.vxl";
    FILE *legacyFile = fopen(legacyPath, "w");
    assert(legacyFile != NULL);
    assert(fprintf(legacyFile, "VOXEL_FRONTIER_WORLD 1 %d\n", seed) > 0);
    assert(fclose(legacyFile) == 0);
    assert(WorldLoad(&legacy, legacyPath));
    assert(WorldLoad(&legacyRepeated, legacyPath));
    assert(legacy.generatorVersion == 1);
    assert(WorldGetWidth(&legacy) == 64);
    assert(WorldGetDepth(&legacy) == 64);
    const int legacyBase = WorldGetSurfaceHeight(&legacy, 10, 11);
    assert(WorldGetBlock(&legacy, 10, legacyBase + 1, 8) == BLOCK_AIR);
    assert(WorldGetBlock(&legacy, 10, legacyBase + 2, 8) == BLOCK_AIR);
    assert(WorldGetBlock(&legacy, 8, legacyBase + 2, 8) == BLOCK_GLASS);
    assert(WorldGetBlock(&legacy, 8, legacyBase, 9) == BLOCK_PLANK);
    assert(WorldGetBlock(&legacy, 9, legacyBase + 1, 10) == BLOCK_FURNITURE);
    for (int z = 0; z < WorldGetDepth(&legacy); z++) {
        for (int x = 0; x < WorldGetWidth(&legacy); x++) {
            assert(WorldGetSurfaceHeight(&legacy, x, z) ==
                   WorldGetSurfaceHeight(&legacyRepeated, x, z));
        }
    }
    assert(remove(legacyPath) == 0);

    const char *cityLegacyPath = "build/test-city-legacy-world.vxl";
    FILE *cityLegacyFile = fopen(cityLegacyPath, "w");
    assert(cityLegacyFile != NULL);
    assert(fprintf(cityLegacyFile,
                   "VOXEL_FRONTIER_WORLD 4 3 %d 525.0 360.0 0 0 0 500 0 0.0 0\n",
                   seed) > 0);
    assert(fclose(cityLegacyFile) == 0);
    assert(WorldLoad(&legacy, cityLegacyPath));
    assert(legacy.generatorVersion == 3);
    assert(WorldGetWidth(&legacy) == 192);
    assert(WorldGetDepth(&legacy) == 192);
    assert(legacy.buildingCount == 4);
    assert(remove(cityLegacyPath) == 0);

    const char *versionTwoPath = "build/test-version-two-world.vxl";
    FILE *versionTwoFile = fopen(versionTwoPath, "w");
    assert(versionTwoFile != NULL);
    assert(fprintf(versionTwoFile, "VOXEL_FRONTIER_WORLD 2 2 %d 525.0 360.0\n",
                   seed) > 0);
    assert(fclose(versionTwoFile) == 0);
    assert(WorldLoad(&loaded, versionTwoPath));
    assert(loaded.generatorVersion == 2);
    assert(WorldGetWidth(&loaded) == 128);
    assert(loaded.timeOfDayMinutes == 525.0);
    assert(loaded.elapsedGameMinutes == 360.0);
    assert(loaded.visitedBuildingMask == 0);
    assert(remove(versionTwoPath) == 0);

    const char *versionThreePath = "build/test-version-three-world.vxl";
    FILE *versionThreeFile = fopen(versionThreePath, "w");
    assert(versionThreeFile != NULL);
    assert(fprintf(versionThreeFile, "VOXEL_FRONTIER_WORLD 3 2 %d 525.0 360.0 3\n",
                   seed) > 0);
    assert(fclose(versionThreeFile) == 0);
    assert(WorldLoad(&loaded, versionThreePath));
    assert(loaded.generatorVersion == 2);
    assert(WorldGetWidth(&loaded) == 128);
    assert(loaded.visitedBuildingMask == 3u);
    assert(loaded.money == 500);
    assert(remove(versionThreePath) == 0);

    const char *versionFourPath = "build/test-version-four-world.vxl";
    FILE *versionFourFile = fopen(versionFourPath, "w");
    assert(versionFourFile != NULL);
    assert(fprintf(versionFourFile,
                   "VOXEL_FRONTIER_WORLD 4 4 %d 480.0 0.0 0 0 0 500 0 0.0 0\n",
                   seed) > 0);
    assert(fclose(versionFourFile) == 0);
    assert(WorldLoad(&loaded, versionFourPath));
    assert(loaded.generatorVersion == 4);
    assert(WorldGetWidth(&loaded) == 256);
    assert(WorldGetPedestrianCount(&loaded) == WORLD_V4_PEDESTRIAN_COUNT);
    assert(WorldGetTrafficCount(&loaded) == WORLD_V4_TRAFFIC_COUNT);
    int legacyHomeFound = 0;
    for (int index = 0; index < loaded.buildingCount; index++) {
        if (loaded.buildings[index].kind == BUILDING_HOME) {
            legacyHomeFound++;
            assert(loaded.buildings[index].size == 17);
        }
        assert(loaded.buildings[index].kind != BUILDING_SCHOOL);
    }
    assert(legacyHomeFound == 1);
    assert(remove(versionFourPath) == 0);

    const char *versionFivePath = "build/test-version-five-world.vxl";
    FILE *versionFiveFile = fopen(versionFivePath, "w");
    assert(versionFiveFile != NULL);
    assert(fprintf(versionFiveFile,
        "VOXEL_FRONTIER_WORLD 5 4 1878484885 565.956775773 85.956775773 "
        "1073742080 0 2 0 500 0 0 100 0 0 380.205 0 0 0 0 0 206 206 7 "
        "0.000 0.000 0 0.000 0.000 0.000 0.000 0.000\n") > 0);
    assert(fclose(versionFiveFile) == 0);
    assert(WorldLoad(&loaded, versionFivePath));
    assert(loaded.generatorVersion == 4);
    assert(WorldGetPedestrianCount(&loaded) == WORLD_V4_PEDESTRIAN_COUNT);
    assert(remove(versionFivePath) == 0);

    const char *versionSixPath = "build/test-version-six-world.vxl";
    FILE *versionSixFile = fopen(versionSixPath, "w");
    assert(versionSixFile != NULL);
    assert(fprintf(versionSixFile,
        "VOXEL_FRONTIER_WORLD 6 5 445566 480.0 0.0 0 0 0 0 500 2 1 "
        "100 0 -1 0.0 0 1 1 0 0 0 0 0 0.0 0.0 0 0.0 0.0 0.0 0.0 0.0 "
        "0 0\n") > 0);
    assert(fclose(versionSixFile) == 0);
    assert(WorldLoad(&loaded, versionSixPath));
    assert(loaded.generatorVersion == 5);
    assert(WorldInventoryCount(&loaded, ITEM_FOOD) == 2);
    assert(WorldInventoryCount(&loaded, ITEM_BAT) == 1);
    assert(WorldInventoryCount(&loaded, ITEM_ROOF_KEY) == 1);
    assert(remove(versionSixPath) == 0);

    const char *versionSixLayoutPath = "build/test-version-six-layout.vxl";
    FILE *versionSixLayoutFile = fopen(versionSixLayoutPath, "w");
    assert(versionSixLayoutFile != NULL);
    assert(fprintf(versionSixLayoutFile,
        "VOXEL_FRONTIER_WORLD 2 6 %d 480.0 0.0\n", seed) > 0);
    assert(fclose(versionSixLayoutFile) == 0);
    assert(WorldLoad(&loaded, versionSixLayoutPath));
    assert(loaded.generatorVersion == 6);
    assert(WorldGetWidth(&loaded) == 256);
    assert(WorldGetDepth(&loaded) == 256);
    assert(loaded.money == 500);
    assert(WorldGetPedestrianCount(&loaded) == 20);
    assert(WorldGetTrafficCount(&loaded) == 12);
    assert(remove(versionSixLayoutPath) == 0);

    static World inventoryTest;
    assert(WorldInventoryAdd(&inventoryTest, ITEM_FOOD, 2550));
    assert(WorldInventoryCount(&inventoryTest, ITEM_FOOD) == 2550);
    assert(!WorldInventoryAdd(&inventoryTest, ITEM_FOOD, 1));
    assert(WorldInventoryRemove(&inventoryTest, ITEM_FOOD, 1));
    assert(WorldInventoryAdd(&inventoryTest, ITEM_FOOD, 1));

    const char *listDirectory = "build/test-world-list";
    assert(mkdir(listDirectory, 0755) == 0);
    assert(WorldSave(&first, "build/test-world-list/world-120394.vxl"));
    assert(WorldSave(&different, "build/test-world-list/world-120395.vxl"));
    assert(WorldSave(&first, "build/test-world-list/autosave.vxl"));
    int savedSeeds[4];
    assert(WorldListSavedSeeds(listDirectory, savedSeeds, 4) == 2);
    assert(savedSeeds[0] == 120394);
    assert(savedSeeds[1] == 120395);
    int deletedLatest = 0;
    assert(WorldDeleteSaved(listDirectory,
                            "build/test-world-list/autosave.vxl",
                            120395, &deletedLatest));
    assert(deletedLatest == 0);
    assert(WorldLoad(&loaded, "build/test-world-list/autosave.vxl"));
    assert(loaded.seed == 120394);
    assert(WorldListSavedSeeds(listDirectory, savedSeeds, 4) == 1);
    assert(savedSeeds[0] == 120394);
    assert(WorldDeleteSaved(listDirectory,
                            "build/test-world-list/autosave.vxl",
                            120394, &deletedLatest));
    assert(deletedLatest == 1);
    assert(WorldListSavedSeeds(listDirectory, savedSeeds, 4) == 0);
    assert(rmdir(listDirectory) == 0);

    puts("World generation tests passed.");
    return 0;
}
