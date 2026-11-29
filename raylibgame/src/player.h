#ifndef PLAYER_H
#define PLAYER_H

#include "raylib.h"
#include "world.h"

typedef struct ParkedVehicle {
    bool parked;
    Vector3 position;
    float yaw;
} ParkedVehicle;

typedef struct Player {
    Vector3 position;
    float verticalVelocity;
    float yaw;
    float pitch;
    float cameraRoll;
    float walkCycle;
    float cameraBob;
    float knockbackX;
    float knockbackZ;
    float speedMultiplier;
    int vehicleType;
    float vehicleYaw;
    ParkedVehicle parkedVehicles[VEHICLE_TYPE_COUNT];
    bool drivingVehicle;
    bool crouching;
    bool worldPositionActive;
    Camera3D camera;
} Player;

void PlayerSpawn(Player *player, const World *world);
float PlayerGetVehicleSpeed(int vehicleType);
int PlayerGetGroundHeight(const World *world, float x, float z, float currentY);
bool PlayerIsPositionBlocked(const World *world, Vector3 position,
                             bool crouching);
bool PlayerFindExteriorPosition(const World *world,
                                const WorldBuilding *building,
                                Vector3 from, Vector3 *destination);
void PlayerUpdate(Player *player, const World *world, float deltaTime,
                  int forwardKey, int backwardKey, int leftKey, int rightKey,
                  int jumpKey, int crouchKey);
void PlayerUpdateCamera(Player *player);

#endif
