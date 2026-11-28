#include "player.h"

#include <math.h>
#include <stddef.h>

#define PLAYER_EYE_HEIGHT 1.65f
#define PLAYER_MOVE_SPEED 6.0f
#define PLAYER_CROUCH_SPEED 2.8f
#define VEHICLE_MOVE_SPEED 11.0f
#define PLAYER_JUMP_SPEED 8.0f
#define PLAYER_GRAVITY 22.0f
#define PLAYER_STEP_HEIGHT 1.25f
#define MOUSE_SENSITIVITY 0.0025f

static bool IsBlocked(const World *world, float x, float y, float z,
                      bool crouching)
{
    const float radius = 0.25f;
    const float offsets[2] = { -radius, radius };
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
                if (block != BLOCK_AIR) {
                    return true;
                }
            }
        }
    }

    return false;
}

void PlayerSpawn(Player *player, const World *world)
{
    if (player == NULL || world == NULL) return;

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
    player->verticalVelocity = 0.0f;
    player->knockbackX = 0.0f;
    player->knockbackZ = 0.0f;
    player->speedMultiplier = 1.0f;
    player->vehicleType = world->selectedVehicleType;
    player->yaw = PI;
    player->pitch = 0.0f;
    player->drivingVehicle = false;
    player->crouching = false;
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
    if (player->pitch > 1.45f) player->pitch = 1.45f;
    if (player->pitch < -1.45f) player->pitch = -1.45f;
    player->crouching = !player->drivingVehicle && IsKeyDown(crouchKey);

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

    const float moveLength = sqrtf(moveX * moveX + moveZ * moveZ);
    if (moveLength > 0.0f) {
        const float vehicleSpeed =
            player->vehicleType >= VEHICLE_BASIC_SCOOTER &&
            player->vehicleType <= VEHICLE_PRO_SCOOTER ? 8.0f :
            player->vehicleType >= VEHICLE_BASIC_SKATEBOARD &&
            player->vehicleType <= VEHICLE_PRO_SKATEBOARD ? 5.2f :
            VEHICLE_MOVE_SPEED;
        const float moveSpeed = player->drivingVehicle ? vehicleSpeed :
                                player->crouching ? PLAYER_CROUCH_SPEED :
                                                    PLAYER_MOVE_SPEED;
        moveX = moveX / moveLength * moveSpeed * player->speedMultiplier *
                deltaTime;
        moveZ = moveZ / moveLength * moveSpeed * player->speedMultiplier *
                deltaTime;

        const float candidateX = player->position.x + moveX;
        const int terrainX = (int)floorf(candidateX);
        const int terrainZ = (int)floorf(player->position.z);
        const int surfaceX = WorldGetGroundHeight(world, terrainX, terrainZ,
                                                  player->position.y);
        if (candidateX >= 0.35f && candidateX < WorldGetWidth(world) - 0.35f &&
            surfaceX >= 0 && (float)surfaceX <= player->position.y + PLAYER_STEP_HEIGHT &&
            !IsBlocked(world, candidateX, player->position.y, player->position.z,
                       player->crouching)) {
            player->position.x = candidateX;
        }

        const float candidateZ = player->position.z + moveZ;
        const int terrainXAfterMove = (int)floorf(player->position.x);
        const int terrainZAfterMove = (int)floorf(candidateZ);
        const int surfaceZ = WorldGetGroundHeight(world, terrainXAfterMove,
                                                  terrainZAfterMove,
                                                  player->position.y);
        if (candidateZ >= 0.35f && candidateZ < WorldGetDepth(world) - 0.35f &&
            surfaceZ >= 0 && (float)surfaceZ <= player->position.y + PLAYER_STEP_HEIGHT &&
            !IsBlocked(world, player->position.x, player->position.y, candidateZ,
                       player->crouching)) {
            player->position.z = candidateZ;
        }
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

    const int groundHeight = WorldGetGroundHeight(world,
                                                   (int)floorf(player->position.x),
                                                   (int)floorf(player->position.z),
                                                   player->position.y);
    if (groundHeight > 0 && player->position.y <= (float)groundHeight &&
        player->verticalVelocity <= 0.0f) {
        player->position.y = (float)groundHeight;
        player->verticalVelocity = 0.0f;
        if (!player->drivingVehicle && IsKeyPressed(jumpKey)) {
            player->verticalVelocity = PLAYER_JUMP_SPEED;
        }
    } else {
        player->verticalVelocity -= PLAYER_GRAVITY * deltaTime;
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

    const float eyeHeight = player->crouching ? 1.05f : PLAYER_EYE_HEIGHT;
    player->camera.position = (Vector3){ player->position.x,
                                         player->position.y + eyeHeight,
                                         player->position.z };
    player->camera.target = (Vector3){ player->camera.position.x + forward.x,
                                       player->camera.position.y + forward.y,
                                       player->camera.position.z + forward.z };
    player->camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    player->camera.fovy = 75.0f;
    player->camera.projection = CAMERA_PERSPECTIVE;
}
