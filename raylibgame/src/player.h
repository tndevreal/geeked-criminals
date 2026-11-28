#ifndef PLAYER_H
#define PLAYER_H

#include "raylib.h"
#include "world.h"

typedef struct Player {
    Vector3 position;
    float verticalVelocity;
    float yaw;
    float pitch;
    float knockbackX;
    float knockbackZ;
    float speedMultiplier;
    int vehicleType;
    bool drivingVehicle;
    bool crouching;
    Camera3D camera;
} Player;

void PlayerSpawn(Player *player, const World *world);
void PlayerUpdate(Player *player, const World *world, float deltaTime,
                  int forwardKey, int backwardKey, int leftKey, int rightKey,
                  int jumpKey, int crouchKey);
void PlayerUpdateCamera(Player *player);

#endif
