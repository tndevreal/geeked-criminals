#include "player.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define PLAYER_EYE_HEIGHT 1.65f
#define PLAYER_MOVE_SPEED 6.0f
#define PLAYER_CROUCH_SPEED 2.8f
#define PLAYER_JUMP_SPEED 8.0f
#define PLAYER_GRAVITY 22.0f
#define PLAYER_STEP_HEIGHT 1.25f
#define MOUSE_SENSITIVITY 0.0025f
#define PLAYER_COLLISION_RADIUS 0.25f

static bool IsBlocked(const World *world, float x, float y, float z,
                      bool crouching)
{
    const float offsets[2] = {
        -PLAYER_COLLISION_RADIUS, PLAYER_COLLISION_RADIUS
    };
    const int footY = (int)floorf(y + 0.05f);
    const float height = crouching ? 1.1f : PLAYER_EYE_HEIGHT;
    const int headY = (int)floorf(y + height);

    for (int xCorner = 0; xCorner < 2; xCorner++) {
        for (int zCorner = 0; zCorner < 2; zCorner++) {
            const int sampleX = (int)floorf(x + offsets[xCorner]);
            const int sampleZ = (int)floorf(z + offsets[zCorner]);
            for (int yCell = footY; yCell <= headY; yCell++) {
                const BlockType block =
                    WorldGetBlock(world, sampleX, yCell, sampleZ);
                if (block == BLOCK_DOOR &&
                    !WorldIsDoorClosed(world, sampleX, sampleZ)) {
                    continue;
                }
                if (block == BLOCK_STAIRS || block == BLOCK_ELEVATOR) continue;
                if (block == BLOCK_WATER) continue;
                if (block != BLOCK_AIR) {
                    return true;
                }
            }
        }
    }

    return false;
}

static bool IsInWater(const World *world, const Player *player)
{
    const int x = (int)floorf(player->position.x);
    const int z = (int)floorf(player->position.z);
    const int footY = (int)floorf(player->position.y + 0.25f);
    const int torsoY = (int)floorf(player->position.y + 1.0f);
    return WorldGetBlock(world, x, footY, z) == BLOCK_WATER ||
           WorldGetBlock(world, x, torsoY, z) == BLOCK_WATER;
}

int PlayerGetGroundHeight(const World *world, float x, float z, float currentY)
{
    if (world == NULL) return -1;

    const float offsets[2] = {
        -PLAYER_COLLISION_RADIUS, PLAYER_COLLISION_RADIUS
    };
    int ground = -1;
    for (int xCorner = 0; xCorner < 2; xCorner++) {
        for (int zCorner = 0; zCorner < 2; zCorner++) {
            const int sampleX = (int)floorf(x + offsets[xCorner]);
            const int sampleZ = (int)floorf(z + offsets[zCorner]);
            const int height = WorldGetGroundHeight(world, sampleX, sampleZ,
                                                    currentY);
            if (height > ground) ground = height;
        }
    }
    return ground;
}

float PlayerGetVehicleSpeed(int vehicleType)
{
    switch (vehicleType) {
        case VEHICLE_COMPACT_CAR: return 16.0f;
        case VEHICLE_SEDAN: return 20.0f;
        case VEHICLE_SPORTS_CAR: return 26.0f;
        case VEHICLE_LUXURY_CAR: return 34.0f;
        case VEHICLE_BASIC_SCOOTER: return 11.0f;
        case VEHICLE_CITY_SCOOTER: return 14.0f;
        case VEHICLE_PRO_SCOOTER: return 18.0f;
        case VEHICLE_BASIC_SKATEBOARD: return 8.0f;
        case VEHICLE_STREET_SKATEBOARD: return 11.0f;
        case VEHICLE_PRO_SKATEBOARD: return 14.0f;
        default: return 0.0f;
    }
}

bool PlayerIsPositionBlocked(const World *world, Vector3 position,
                             bool crouching)
{
    if (world == NULL) return true;
    return IsBlocked(world, position.x, position.y, position.z, crouching);
}

static bool IsInsideBuildingFootprint(const WorldBuilding *building,
                                     float x, float z)
{
    return x >= (float)building->originX + 1.0f &&
           x < (float)(building->originX + building->size - 1) &&
           z >= (float)building->originZ + 1.0f &&
           z < (float)(building->originZ + building->size - 1);
}

bool PlayerFindExteriorPosition(const World *world,
                                const WorldBuilding *building,
                                Vector3 from, Vector3 *destination)
{
    if (world == NULL || building == NULL || destination == NULL) return false;

    float bestDistance = INFINITY;
    bool found = false;
    for (int offset = 1; offset < building->size - 1; offset++) {
        const int outsideX[4] = {
            building->originX + offset,
            building->originX + offset,
            building->originX - 1,
            building->originX + building->size
        };
        const int outsideZ[4] = {
            building->originZ - 1,
            building->originZ + building->size,
            building->originZ + offset,
            building->originZ + offset
        };
        for (int side = 0; side < 4; side++) {
            const int x = outsideX[side];
            const int z = outsideZ[side];
            if (x < 1 || z < 1 || x >= WorldGetWidth(world) - 1 ||
                z >= WorldGetDepth(world) - 1) continue;

            const float floorHeight =
                (float)WorldGetSurfaceHeight(world, x, z) + 1.0f;
            const int ground = PlayerGetGroundHeight(
                world, (float)x + 0.5f, (float)z + 0.5f, floorHeight);
            if (ground < 0) continue;
            const Vector3 candidate = {
                (float)x + 0.5f, (float)ground, (float)z + 0.5f
            };
            if (IsInsideBuildingFootprint(building, candidate.x, candidate.z) ||
                IsBlocked(world, candidate.x, candidate.y, candidate.z, false)) {
                continue;
            }
            const float dx = candidate.x - from.x;
            const float dz = candidate.z - from.z;
            const float distance = dx * dx + dz * dz;
            if (distance < bestDistance) {
                bestDistance = distance;
                *destination = candidate;
                found = true;
            }
        }
    }
    return found;
}

void PlayerSpawn(Player *player, const World *world)
{
    if (player == NULL || world == NULL) return;

    memset(player->parkedVehicles, 0, sizeof(player->parkedVehicles));
    if (world->playerPositionValid) {
        player->position = (Vector3){ world->playerX, world->playerY,
                                      world->playerZ };
        player->yaw = world->playerYaw;
    } else {
        const int spawnX = world->generatorVersion >= 4 ? world->homeX :
                           WorldGetWidth(world) / 2;
        const int spawnZ = world->generatorVersion >= 4 ? world->homeZ :
                           WorldGetDepth(world) / 2;
        const int spawnY = world->generatorVersion >= 4 && world->homeY > 0 ?
                           world->homeY :
                           WorldGetSurfaceHeight(world, spawnX, spawnZ) + 1;
        player->position = (Vector3){ (float)spawnX + 0.5f,
                                      (float)spawnY,
                                      (float)spawnZ + 0.5f };
        player->yaw = PI;
    }
    player->cameraRoll = 0.0f;
    player->verticalVelocity = 0.0f;
    player->walkCycle = 0.0f;
    player->cameraBob = 0.0f;
    player->knockbackX = 0.0f;
    player->knockbackZ = 0.0f;
    player->speedMultiplier = 1.0f;
    player->vehicleType = world->selectedVehicleType;
    player->vehicleYaw = player->yaw;
    player->pitch = 0.0f;
    player->drivingVehicle = false;
    player->crouching = false;
    player->worldPositionActive = true;
    PlayerUpdateCamera(player);
}

void PlayerUpdate(Player *player, const World *world, float deltaTime,
                  int forwardKey, int backwardKey, int leftKey, int rightKey,
                  int jumpKey, int crouchKey)
{
    if (player == NULL || world == NULL) return;
    if (deltaTime > 0.05f) deltaTime = 0.05f;

    const Vector2 mouseDelta = GetMouseDelta();
    player->yaw -= mouseDelta.x * MOUSE_SENSITIVITY;
    player->pitch -= mouseDelta.y * MOUSE_SENSITIVITY;
    const bool gamepadAvailable = IsGamepadAvailable(0);
    float stickX = 0.0f;
    float stickY = 0.0f;
    if (gamepadAvailable) {
        stickX = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X);
        stickY = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
        if (fabsf(stickX) < 0.18f) stickX = 0.0f;
        if (fabsf(stickY) < 0.18f) stickY = 0.0f;
        float lookX = GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_X);
        float lookY = GetGamepadAxisMovement(0, GAMEPAD_AXIS_RIGHT_Y);
        if (fabsf(lookX) < 0.18f) lookX = 0.0f;
        if (fabsf(lookY) < 0.18f) lookY = 0.0f;
        player->yaw -= lookX * 1.8f * deltaTime;
        player->pitch -= lookY * 1.5f * deltaTime;
    }
    if (player->pitch > 1.45f) player->pitch = 1.45f;
    if (player->pitch < -1.45f) player->pitch = -1.45f;
    const bool inWater = !player->drivingVehicle && IsInWater(world, player);
    player->crouching = !player->drivingVehicle &&
        (IsKeyDown(crouchKey) ||
         (gamepadAvailable &&
          IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1)));

    const float forwardX = sinf(player->yaw);
    const float forwardZ = cosf(player->yaw);
    const float rightX = -cosf(player->yaw);
    const float rightZ = sinf(player->yaw);
    float moveX = 0.0f;
    float moveZ = 0.0f;

    if (IsKeyDown(forwardKey)) {
        moveX += forwardX;
        moveZ += forwardZ;
    }
    if (IsKeyDown(backwardKey)) {
        moveX -= forwardX;
        moveZ -= forwardZ;
    }
    if (IsKeyDown(rightKey)) {
        moveX += rightX;
        moveZ += rightZ;
    }
    if (IsKeyDown(leftKey)) {
        moveX -= rightX;
        moveZ -= rightZ;
    }
    moveX += stickX;
    moveZ -= stickY;

    const float moveLength = sqrtf(moveX * moveX + moveZ * moveZ);
    if (moveLength > 0.0f) {
        const Vector3 movementStart = player->position;
        const float vehicleSpeed = PlayerGetVehicleSpeed(player->vehicleType);
        const float moveSpeed = player->drivingVehicle ? vehicleSpeed :
                                player->crouching ? PLAYER_CROUCH_SPEED :
                                PLAYER_MOVE_SPEED * (inWater ? 0.55f : 1.0f);
        moveX = moveX / moveLength * moveSpeed * player->speedMultiplier *
                deltaTime;
        moveZ = moveZ / moveLength * moveSpeed * player->speedMultiplier *
                deltaTime;

        const float candidateX = player->position.x + moveX;
        const int surfaceX = PlayerGetGroundHeight(
            world, candidateX, player->position.z, player->position.y);
        const float candidateY = surfaceX > player->position.y ?
                                 (float)surfaceX : player->position.y;
        if (candidateX >= 0.35f && candidateX < WorldGetWidth(world) - 0.35f &&
            surfaceX >= 0 && (float)surfaceX <= player->position.y + PLAYER_STEP_HEIGHT &&
            !IsBlocked(world, candidateX, candidateY, player->position.z,
                       player->crouching)) {
            player->position.x = candidateX;
            if (candidateY > player->position.y) player->position.y = candidateY;
        }

        const float candidateZ = player->position.z + moveZ;
        const int surfaceZ = PlayerGetGroundHeight(
            world, player->position.x, candidateZ, player->position.y);
        const float candidateZy = surfaceZ > player->position.y ?
                                  (float)surfaceZ : player->position.y;
        if (candidateZ >= 0.35f && candidateZ < WorldGetDepth(world) - 0.35f &&
            surfaceZ >= 0 && (float)surfaceZ <= player->position.y + PLAYER_STEP_HEIGHT &&
            !IsBlocked(world, player->position.x, candidateZy, candidateZ,
                       player->crouching)) {
            player->position.z = candidateZ;
            if (candidateZy > player->position.y) player->position.y = candidateZy;
        }
        const float movedX = player->position.x - movementStart.x;
        const float movedZ = player->position.z - movementStart.z;
        if (player->drivingVehicle &&
            movedX * movedX + movedZ * movedZ > 0.0001f) {
            player->vehicleYaw = atan2f(movedX, movedZ);
        }
    }

    const bool walking = moveLength > 0.0f &&
                         fabsf(player->verticalVelocity) < 0.1f &&
                         !player->drivingVehicle;
    if (walking) {
        player->walkCycle += deltaTime *
            (player->crouching ? 6.0f : 10.0f);
    }

    if (fabsf(player->knockbackX) + fabsf(player->knockbackZ) > 0.05f) {
        const float candidateX = player->position.x +
                                 player->knockbackX * deltaTime;
        const float candidateZ = player->position.z +
                                 player->knockbackZ * deltaTime;
        if (!IsBlocked(world, candidateX, player->position.y, candidateZ,
                       player->crouching) &&
            candidateX >= 0.35f && candidateX < WorldGetWidth(world) - 0.35f &&
            candidateZ >= 0.35f && candidateZ < WorldGetDepth(world) - 0.35f) {
            player->position.x = candidateX;
            player->position.z = candidateZ;
        }
        const float decay = expf(-5.0f * deltaTime);
        player->knockbackX *= decay;
        player->knockbackZ *= decay;
    } else {
        player->knockbackX = 0.0f;
        player->knockbackZ = 0.0f;
    }

    const int groundHeight = PlayerGetGroundHeight(
        world, player->position.x, player->position.z, player->position.y);
    if (groundHeight > 0 && player->position.y <= (float)groundHeight &&
        player->verticalVelocity <= 0.0f) {
        player->position.y = (float)groundHeight;
        player->verticalVelocity = 0.0f;
        if (!player->drivingVehicle &&
            (IsKeyPressed(jumpKey) ||
             (gamepadAvailable &&
              IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)))) {
            player->verticalVelocity = PLAYER_JUMP_SPEED;
        }
    } else {
        const float gravity = PLAYER_GRAVITY * (inWater ? 0.45f : 1.0f);
        player->verticalVelocity -= gravity * deltaTime;
        if (inWater && player->verticalVelocity < -3.0f) {
            player->verticalVelocity = -3.0f;
        }
        const float candidateY = player->position.y + player->verticalVelocity * deltaTime;
        if (player->verticalVelocity > 0.0f &&
            IsBlocked(world, player->position.x, candidateY, player->position.z,
                      player->crouching)) {
            player->verticalVelocity = 0.0f;
        } else {
            player->position.y = candidateY;
        }
        if (groundHeight > 0 && player->position.y < (float)groundHeight) {
            player->position.y = (float)groundHeight;
            player->verticalVelocity = 0.0f;
        }
    }

    const float bobTarget = walking ?
        sinf(player->walkCycle * 2.0f) * 0.035f : 0.0f;
    player->cameraBob += (bobTarget - player->cameraBob) *
                         fminf(1.0f, deltaTime * 12.0f);
    PlayerUpdateCamera(player);
}

void PlayerUpdateCamera(Player *player)
{
    if (player == NULL) return;

    const float horizontal = cosf(player->pitch);
    const Vector3 forward = {
        sinf(player->yaw) * horizontal,
        sinf(player->pitch),
        cosf(player->yaw) * horizontal
    };
    const Vector3 right = { -cosf(player->yaw), 0.0f, sinf(player->yaw) };
    const Vector3 levelUp = {
        -sinf(player->yaw) * sinf(player->pitch),
        cosf(player->pitch),
        -cosf(player->yaw) * sinf(player->pitch)
    };
    const float rollCos = cosf(player->cameraRoll);
    const float rollSin = sinf(player->cameraRoll);
    const Vector3 up = {
        levelUp.x * rollCos + right.x * rollSin,
        levelUp.y * rollCos + right.y * rollSin,
        levelUp.z * rollCos + right.z * rollSin
    };

    const float eyeHeight = (player->crouching ? 1.05f : PLAYER_EYE_HEIGHT) +
                            player->cameraBob;
    player->camera.position = (Vector3){ player->position.x,
                                         player->position.y + eyeHeight,
                                         player->position.z };
    player->camera.target = (Vector3){ player->camera.position.x + forward.x,
                                       player->camera.position.y + forward.y,
                                       player->camera.position.z + forward.z };
    player->camera.up = up;
    player->camera.fovy = 75.0f;
    player->camera.projection = CAMERA_PERSPECTIVE;
}
