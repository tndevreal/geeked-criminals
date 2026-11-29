#include "player.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    static World world;
    static World loaded;
    static Player player;
    const char *path = "build/test-player-world.vxl";

    WorldGenerate(&world, 271828);
    const int riverX = 400;
    const int riverZ = (int)lroundf(70.0f + (float)(riverX - 256) +
        sinf((float)riverX * 0.02f) * 9.0f);
    assert(WorldGetBlock(&world, riverX, 5, riverZ) == BLOCK_WATER);
    assert(PlayerGetGroundHeight(&world, (float)riverX + 0.5f,
                                 (float)riverZ + 0.5f, 4.0f) == 2);
    assert(!PlayerIsPositionBlocked(&world,
        (Vector3){ (float)riverX + 0.5f, 2.0f, (float)riverZ + 0.5f },
        false));
    const int bridgeZ = (int)lroundf(70.0f + (float)(384 - 256) +
        sinf(384.0f * 0.02f) * 9.0f);
    assert(WorldGetGroundHeight(&world, 384, bridgeZ, 7.0f) == 7);
    assert(PlayerGetVehicleSpeed(VEHICLE_COMPACT_CAR) > 11.0f);
    assert(PlayerGetVehicleSpeed(VEHICLE_SEDAN) >
           PlayerGetVehicleSpeed(VEHICLE_COMPACT_CAR));
    assert(PlayerGetVehicleSpeed(VEHICLE_SPORTS_CAR) >
           PlayerGetVehicleSpeed(VEHICLE_SEDAN));
    assert(PlayerGetVehicleSpeed(VEHICLE_LUXURY_CAR) == 34.0f);
    assert(PlayerGetVehicleSpeed(VEHICLE_LUXURY_CAR) >= 4.0f * 8.45f);
    assert(PlayerGetVehicleSpeed(VEHICLE_PRO_SCOOTER) > 8.0f);
    assert(PlayerGetVehicleSpeed(VEHICLE_PRO_SKATEBOARD) > 5.2f);

    const int furnitureX = 311;
    const int furnitureZ = 55;
    const int furnitureBase = WorldGetSurfaceHeight(&world, furnitureX,
                                                    furnitureZ);
    assert(WorldGetBlock(&world, furnitureX, furnitureBase + 1,
                         furnitureZ) == BLOCK_FURNITURE);
    const Vector3 insideFurniture = {
        (float)furnitureX + 0.5f, (float)furnitureBase + 1.0f,
        (float)furnitureZ + 0.5f
    };
    const Vector3 onFurniture = {
        insideFurniture.x, (float)furnitureBase + 2.0f, insideFurniture.z
    };
    assert(PlayerIsPositionBlocked(&world, insideFurniture, false));
    assert(!PlayerIsPositionBlocked(&world, onFurniture, false));
    assert(WorldGetGroundHeight(&world, furnitureX, furnitureZ,
                                (float)furnitureBase + 1.0f) ==
           furnitureBase + 2);

    const WorldBuilding *store = NULL;
    for (int index = 0; index < world.buildingCount; index++) {
        if (world.buildings[index].kind == BUILDING_FOOD_SHOP) {
            store = &world.buildings[index];
            break;
        }
    }
    assert(store != NULL);
    const int counterX = store->originX + store->size - 3;
    const int counterZ = store->originZ + 2;
    const int counterY = store->baseHeight + 1;
    assert(WorldGetBlock(&world, counterX, counterY, counterZ) ==
           BLOCK_REGISTER);
    const Vector3 counterEdge = {
        (float)counterX - 0.2f, (float)counterY,
        (float)counterZ + 0.5f
    };
    assert(PlayerIsPositionBlocked(&world, counterEdge, false));
    assert(PlayerGetGroundHeight(&world, counterEdge.x, counterEdge.z,
                                 counterEdge.y) == counterY + 1);
    const Vector3 aboveCounter = {
        counterEdge.x, (float)counterY + 1.0f, counterEdge.z
    };
    assert(!PlayerIsPositionBlocked(&world, aboveCounter, false));

    const WorldBuilding *building = &world.buildings[0];
    const Vector3 inside = {
        (float)building->originX + (float)building->size * 0.5f,
        (float)building->baseHeight + 1.0f,
        (float)building->originZ + (float)building->size * 0.5f
    };
    Vector3 outside;
    assert(PlayerFindExteriorPosition(&world, building, inside, &outside));
    assert(outside.x < (float)building->originX + 1.0f ||
           outside.x >= (float)(building->originX + building->size - 1) ||
           outside.z < (float)building->originZ + 1.0f ||
           outside.z >= (float)(building->originZ + building->size - 1));
    assert(!PlayerIsPositionBlocked(&world, outside, false));

    PlayerSpawn(&player, &world);
    assert(player.position.x == (float)world.homeX + 0.5f);
    assert(player.position.z == (float)world.homeZ + 0.5f);
    player.cameraRoll = 0.25f;
    PlayerUpdateCamera(&player);
    assert(player.camera.up.x > 0.2f);
    player.cameraRoll = 0.0f;
    PlayerUpdateCamera(&player);
    assert(player.camera.up.y > 0.99f);

    world.playerPositionValid = true;
    world.playerX = 87.25f;
    world.playerY = 4.0f;
    world.playerZ = 112.75f;
    world.playerYaw = -0.75f;
    assert(WorldSave(&world, path));
    assert(WorldLoad(&loaded, path));

    PlayerSpawn(&player, &loaded);
    assert(player.position.x == world.playerX);
    assert(player.position.y == world.playerY);
    assert(player.position.z == world.playerZ);
    assert(player.yaw == world.playerYaw);

    assert(remove(path) == 0);
    puts("Player resume tests passed.");
    return EXIT_SUCCESS;
}
