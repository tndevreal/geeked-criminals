#include "player.h"
#include "renderer.h"
#include "settings.h"
#include "world.h"
#include "audio.h"
#include "discord_presence.h"

#include <rlgl.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#define WINDOW_WIDTH 1280
#define WINDOW_HEIGHT 720
#define SETTINGS_PATH "settings.cfg"
#define AUTOSAVE_PATH "worlds/autosave.vxl"
#define MAX_SAVED_WORLDS 256
#define VISIBLE_WORLDS 7
#define AUTOSAVE_INTERVAL_SECONDS 30.0
#define ADMIN_PASSWORD "191113Suvi"

typedef enum GameScreen {
    SCREEN_MENU,
    SCREEN_SETTINGS,
    SCREEN_WORLDS,
    SCREEN_GAME
} GameScreen;

typedef enum BindingAction {
    BINDING_NONE = -1,
    BINDING_FORWARD,
    BINDING_BACKWARD,
    BINDING_LEFT,
    BINDING_RIGHT,
    BINDING_JUMP,
    BINDING_CROUCH,
    BINDING_COUNT
} BindingAction;

typedef enum CityQuest {
    QUEST_VISIT_BUILDINGS,
    QUEST_VISIT_SKYSCRAPER,
    QUEST_FIND_PARK,
    QUEST_BUY_FOOD,
    QUEST_TRAVEL,
    QUEST_BUY_VEHICLE,
    QUEST_BUY_WEAPON,
    QUEST_VISIT_MANY_BUILDINGS,
    QUEST_BUY_ROOF_KEY,
    QUEST_VISIT_ROOF,
    QUEST_ROB_STORE,
    QUEST_SLEEP,
    QUEST_ATTEND_SCHOOL,
    QUEST_BUY_MEDKIT,
    QUEST_BUY_YART,
    QUEST_SAVE_MONEY,
    QUEST_EXPLORE_PARKS,
    QUEST_ROB_THREE_STORES,
    QUEST_TRAVEL_FAR,
    QUEST_VISIT_TWENTY_BUILDINGS,
    QUEST_BUY_SKATEBOARD,
    QUEST_BUY_SCOOTER,
    QUEST_TEXT_DEALER,
    QUEST_MEET_DEALER,
    QUEST_OWN_TWO_RIDES,
    QUEST_BUY_CAR,
    QUEST_ATTEND_TWO_DAYS,
    QUEST_EARN_TWO_THOUSAND,
    QUEST_VISIT_WEAPON_SHOP,
    QUEST_VISIT_DEALERSHIP,
    QUEST_VISIT_FIFTEEN_BUILDINGS,
    QUEST_TRAVEL_ONE_THOUSAND,
    QUEST_ROB_FIVE_STORES,
    QUEST_OWN_THREE_RIDES,
    QUEST_OWN_ALL_WEAPONS,
    QUEST_ATTEND_THREE_DAYS,
    QUEST_CARRY_THREE_MEALS,
    QUEST_SAVE_TWENTY_FIVE_HUNDRED,
    QUEST_BUY_LUXURY_CAR,
    QUEST_TEXT_DEALER_THREE_TIMES,
    QUEST_VISIT_THREE_TOWNS,
    QUEST_VISIT_REGIONAL_STORE,
    QUEST_CROSS_RIVER_BRIDGE,
    QUEST_TRAVEL_FIVE_THOUSAND,
    QUEST_ROB_EIGHT_STORES,
    QUEST_OWN_FIVE_RIDES,
    QUEST_SAVE_FIVE_THOUSAND,
    QUEST_VISIT_ALL_TOWNS,
    CITY_QUEST_COUNT
} CityQuest;

typedef struct QuestDefinition {
    const char *name;
    int reward;
} QuestDefinition;

typedef struct ShopItem {
    WorldItemType type;
    const char *name;
    int price;
    bool vehicle;
    WorldVehicleType vehicleType;
} ShopItem;

typedef struct VapeCloud {
    Vector3 position;
    float age;
    WorldItemType tier;
} VapeCloud;

static const char *inventoryItemNames[ITEM_COUNT] = {
    "Empty", "Meal", "Baseball bat", "Universal key",
    "Mild yart", "Medium yart", "Strong yart", "First-aid kit",
    "Knuckle busters", "Bag of white powder", "Pipe wrench", "Pocket knife"
};

static const QuestDefinition cityQuests[CITY_QUEST_COUNT] = {
    { "Visit three buildings", 40 },
    { "Explore a skyscraper", 75 },
    { "Find a city park", 20 },
    { "Buy a meal", 15 },
    { "Travel 100 metres", 35 },
    { "Buy a vehicle", 100 },
    { "Buy a weapon", 60 },
    { "Explore ten buildings", 100 },
    { "Get a roof access key", 50 },
    { "Visit an unlocked rooftop", 80 },
    { "Rob a register", 100 },
    { "Sleep at home", 10 },
    { "Attend all four school classes", 60 },
    { "Carry a first-aid kit", 25 },
    { "Find a yart at The Plug", 30 },
    { "Save up $1,000", 100 },
    { "Visit all four city parks", 75 },
    { "Rob three different stores", 100 },
    { "Travel 500 metres", 80 },
    { "Explore twenty buildings", 100 },
    { "Buy a skateboard", 20 },
    { "Buy an e-scooter", 35 },
    { "Text the dealer on BlackChat", 25 },
    { "Meet the dealer at your promised location", 50 },
    { "Own two different rides", 75 },
    { "Buy a car", 100 },
    { "Attend school on two school days", 100 },
    { "Earn $2,000", 100 },
    { "Visit the weapon shop", 35 },
    { "Visit the vehicle dealership", 35 },
    { "Explore fifteen buildings", 75 },
    { "Travel 1,000 metres", 100 },
    { "Rob five different stores", 100 },
    { "Own three different rides", 75 },
    { "Collect all four melee weapons", 100 },
    { "Attend school on three school days", 100 },
    { "Carry three meals", 35 },
    { "Save up $2,500", 100 },
    { "Buy the luxury car", 100 },
    { "Text The Plug three times", 50 },
    { "Visit three regional towns", 125 },
    { "Shop at a regional storefront", 100 },
    { "Cross a river bridge", 150 },
    { "Travel 5,000 metres", 175 },
    { "Rob eight different stores", 200 },
    { "Own five different rides", 200 },
    { "Save up $5,000", 250 },
    { "Visit all nine regional towns", 300 }
};
_Static_assert(sizeof(cityQuests) / sizeof(cityQuests[0]) == CITY_QUEST_COUNT,
               "Every quest needs a definition.");

static const char *schoolClassNames[] = {
    "Math", "Science", "History", "English"
};

static const char *bindingNames[BINDING_COUNT] = {
    "Move forward", "Move backward", "Move left", "Move right", "Jump",
    "Crouch"
};

static Vector2 controllerCursor;
static bool controllerCursorInitialized;

static bool GamepadButtonPressed(int button)
{
    return IsGamepadAvailable(0) && IsGamepadButtonPressed(0, button);
}

static bool ActionPressed(int key, int gamepadButton)
{
    return IsKeyPressed(key) || GamepadButtonPressed(gamepadButton);
}

static void UpdateControllerCursor(float deltaTime, bool enabled)
{
    if (!enabled || !IsGamepadAvailable(0)) {
        controllerCursorInitialized = false;
        return;
    }
    if (!controllerCursorInitialized) {
        controllerCursor = GetMousePosition();
        controllerCursorInitialized = true;
    }

    float axisX = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X);
    float axisY = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
    if (fabsf(axisX) < 0.18f) axisX = 0.0f;
    if (fabsf(axisY) < 0.18f) axisY = 0.0f;
    controllerCursor.x += axisX * 520.0f * deltaTime;
    controllerCursor.y += axisY * 520.0f * deltaTime;
    if (controllerCursor.x < 0.0f) controllerCursor.x = 0.0f;
    if (controllerCursor.y < 0.0f) controllerCursor.y = 0.0f;
    if (controllerCursor.x >= (float)GetScreenWidth()) {
        controllerCursor.x = (float)GetScreenWidth() - 1.0f;
    }
    if (controllerCursor.y >= (float)GetScreenHeight()) {
        controllerCursor.y = (float)GetScreenHeight() - 1.0f;
    }
    SetMousePosition((int)controllerCursor.x, (int)controllerCursor.y);
}

static int *GetBinding(Settings *settings, BindingAction action)
{
    switch (action) {
        case BINDING_FORWARD: return &settings->forwardKey;
        case BINDING_BACKWARD: return &settings->backwardKey;
        case BINDING_LEFT: return &settings->leftKey;
        case BINDING_RIGHT: return &settings->rightKey;
        case BINDING_JUMP: return &settings->jumpKey;
        case BINDING_CROUCH: return &settings->crouchKey;
        default: return NULL;
    }
}

static bool Button(Rectangle bounds, const char *label)
{
    const bool hovered = CheckCollisionPointRec(GetMousePosition(), bounds);
    const float pulse = hovered ?
                        1.0f + 0.018f * (0.5f + 0.5f * sinf((float)GetTime() * 8.0f)) :
                        1.0f;
    const Rectangle drawBounds = {
        bounds.x - bounds.width * (pulse - 1.0f) * 0.5f,
        bounds.y - bounds.height * (pulse - 1.0f) * 0.5f,
        bounds.width * pulse,
        bounds.height * pulse
    };
    const Color fill = hovered ? (Color){ 70, 111, 130, 255 } :
                                 (Color){ 43, 61, 72, 255 };
    DrawRectangleRounded(drawBounds, 0.18f, 8, fill);
    DrawRectangleRoundedLines(drawBounds, 0.18f, 8, (Color){ 113, 150, 162, 255 });

    const int fontSize = 22;
    const int textWidth = MeasureText(label, fontSize);
    DrawText(label, (int)(bounds.x + (bounds.width - (float)textWidth) / 2.0f),
             (int)(bounds.y + (bounds.height - (float)fontSize) / 2.0f),
             fontSize, RAYWHITE);
    return hovered && (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) ||
                       GamepadButtonPressed(GAMEPAD_BUTTON_RIGHT_FACE_DOWN));
}

static void DrawCenteredText(const char *text, int y, int fontSize, Color color)
{
    const int width = MeasureText(text, fontSize);
    DrawText(text, (GetScreenWidth() - width) / 2, y, fontSize, color);
}

static const char *GetKeyLabel(int key)
{
    if (key == KEY_SPACE) return "SPACE";

    const char *name = GetKeyName(key);
    return (name != NULL && name[0] != '\0') ? name : "unknown";
}

static const char *GetGraphicsQualityName(int quality)
{
    static const char *names[] = { "Low", "Balanced", "High" };
    if (quality < 0 || quality > 2) return names[0];
    return names[quality];
}

static int CountVisitedBuildings(const World *world)
{
    int visited = 0;
    for (int index = 0; index < world->buildingCount; index++) {
        if (index < 32 &&
            (world->visitedBuildingMask & (1u << (unsigned int)index)) != 0) {
            visited++;
        }
    }
    return visited;
}

static int CountMaskBits(uint32_t mask)
{
    int count = 0;
    while (mask != 0) {
        count += (int)(mask & 1u);
        mask >>= 1;
    }
    return count;
}

static void CompleteQuest(World *world, CityQuest quest, char *message,
                          size_t messageCapacity)
{
    const uint32_t mask = quest < 32 ? 1u << (unsigned int)quest : 0u;
    if ((mask != 0 && (world->completedQuestMask & mask) != 0) ||
        world->activeQuest != (int)quest) return;
    world->completedQuestMask |= mask;
    world->money += cityQuests[quest].reward;
    world->activeQuest = -1;
    world->questStage = (int)quest + 1;
    world->questCooldownRemaining = 30.0f;
    snprintf(message, messageCapacity, "Quest complete: %s  +$%d",
             cityQuests[quest].name, cityQuests[quest].reward);
}

static void SkipActiveQuest(World *world, char *message,
                            size_t messageCapacity)
{
    if (world->activeQuest < 0 ||
        world->activeQuest >= CITY_QUEST_COUNT) return;
    const int skipped = world->activeQuest;
    world->activeQuest = -1;
    world->questStage = skipped + 1;
    world->questCooldownRemaining = 30.0f;
    snprintf(message, messageCapacity, "Quest skipped: %s. Next quest in 30 seconds.",
             cityQuests[skipped].name);
}

static void UpdateQuestProgress(World *world, const Player *player,
                               char *message, size_t messageCapacity)
{
    bool visitedSkyscraper = false;
    bool visitedRegionalStore = false;
    for (int index = 0; index < world->buildingCount; index++) {
        const WorldBuilding *building = &world->buildings[index];
        const bool insideX = player->position.x > building->originX + 1.0f &&
            player->position.x < building->originX + building->size - 1.0f;
        const bool insideZ = player->position.z > building->originZ + 1.0f &&
            player->position.z < building->originZ + building->size - 1.0f;
        const bool insideY = player->position.y >= building->baseHeight + 1.0f &&
            player->position.y < building->baseHeight + building->stories * 4.0f;
        if (insideX && insideZ && insideY) {
            if (index < 32) {
                world->visitedBuildingMask |= 1u << (unsigned int)index;
            }
            if (building->kind == BUILDING_SKYSCRAPER) visitedSkyscraper = true;
            if (index >= 32 &&
                (building->kind == BUILDING_FOOD_SHOP ||
                 building->kind == BUILDING_GENERAL_STORE)) {
                visitedRegionalStore = true;
            }
        }
        if (index < 32 &&
            (world->visitedBuildingMask & (1u << (unsigned int)index)) != 0 &&
            building->kind == BUILDING_SKYSCRAPER) {
            visitedSkyscraper = true;
        }
    }

    for (int town = 0; town < WorldGetRegionalTownCount(world); town++) {
        int townX;
        int townZ;
        if (!WorldGetRegionalTownPosition(world, town, &townX, &townZ)) continue;
        if (fabsf(player->position.x - (float)townX) <= 22.0f &&
            fabsf(player->position.z - (float)townZ) <= 22.0f) {
            world->visitedTownMask |= (uint16_t)(1u << (unsigned int)town);
        }
    }

    for (int index = 0; index < world->parkCount; index++) {
        const WorldPark *park = &world->parks[index];
        if (player->position.x >= park->originX &&
            player->position.x < park->originX + park->size &&
            player->position.z >= park->originZ &&
            player->position.z < park->originZ + park->size) {
            world->visitedParkMask |= 1u << index;
        }
    }

    if (world->activeQuest < 0 || world->activeQuest >= CITY_QUEST_COUNT) return;
    const CityQuest quest = (CityQuest)world->activeQuest;
    switch (quest) {
        case QUEST_VISIT_BUILDINGS:
            if (CountVisitedBuildings(world) >= 3)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_VISIT_SKYSCRAPER:
            if (visitedSkyscraper) CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_FIND_PARK:
            if (world->visitedParkMask != 0)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_BUY_FOOD:
            if (world->foodCount > 0) CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_TRAVEL:
            if (world->distanceTravelled >= 100.0)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_BUY_VEHICLE:
            if (world->vehicleOwned) CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_BUY_WEAPON:
            if (WorldWeaponCount(world) > 0)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_VISIT_MANY_BUILDINGS:
            if (CountVisitedBuildings(world) >= 10)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_BUY_ROOF_KEY:
            if (world->hasRoofKey)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_VISIT_ROOF:
            if (world->visitedRoof)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_ROB_STORE:
            if (world->robbedStoreMask != 0)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_SLEEP:
            if (world->sleptAtHome)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_ATTEND_SCHOOL:
            if (world->schoolClassesAttended >= 4)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_BUY_MEDKIT:
            if (WorldInventoryCount(world, ITEM_MEDKIT) > 0)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_BUY_YART:
            if (WorldInventoryCount(world, ITEM_VAPE_MILD) +
                WorldInventoryCount(world, ITEM_VAPE_MEDIUM) +
                WorldInventoryCount(world, ITEM_VAPE_STRONG) > 0)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_SAVE_MONEY:
            if (world->money >= 1000)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_EXPLORE_PARKS:
            if (CountMaskBits(world->visitedParkMask) >= 4)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_ROB_THREE_STORES:
            if (CountMaskBits(world->robbedStoreMask) +
                CountMaskBits(world->regionalRobbedMask) >= 3)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_TRAVEL_FAR:
            if (world->distanceTravelled >= 500.0)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_VISIT_TWENTY_BUILDINGS:
            if (CountVisitedBuildings(world) >= 20)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_BUY_SKATEBOARD:
            if ((world->vehicleOwnershipMask &
                 ((1u << VEHICLE_BASIC_SKATEBOARD) |
                  (1u << VEHICLE_STREET_SKATEBOARD) |
                  (1u << VEHICLE_PRO_SKATEBOARD))) != 0) {
                CompleteQuest(world, quest, message, messageCapacity);
            }
            break;
        case QUEST_BUY_SCOOTER:
            if ((world->vehicleOwnershipMask &
                 ((1u << VEHICLE_BASIC_SCOOTER) |
                  (1u << VEHICLE_CITY_SCOOTER) |
                  (1u << VEHICLE_PRO_SCOOTER))) != 0) {
                CompleteQuest(world, quest, message, messageCapacity);
            }
            break;
        case QUEST_TEXT_DEALER:
            if (world->dealerTextCount > 0)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_MEET_DEALER:
            if (world->dealerArrived)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_OWN_TWO_RIDES:
            if (CountMaskBits(world->vehicleOwnershipMask) >= 2)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_BUY_CAR:
            if ((world->vehicleOwnershipMask &
                 ((1u << VEHICLE_COMPACT_CAR) | (1u << VEHICLE_SEDAN) |
                  (1u << VEHICLE_SPORTS_CAR) | (1u << VEHICLE_LUXURY_CAR))) != 0) {
                CompleteQuest(world, quest, message, messageCapacity);
            }
            break;
        case QUEST_ATTEND_TWO_DAYS:
            if (world->schoolDaysCompleted >= 2)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_EARN_TWO_THOUSAND:
            if (world->money >= 2000)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_VISIT_WEAPON_SHOP:
        case QUEST_VISIT_DEALERSHIP: {
            const WorldBuildingKind target =
                quest == QUEST_VISIT_WEAPON_SHOP ?
                BUILDING_WEAPON_SHOP : BUILDING_VEHICLE_DEALERSHIP;
            bool visited = false;
            for (int index = 0; index < world->buildingCount; index++) {
                if (index < 32 && world->buildings[index].kind == target &&
                    (world->visitedBuildingMask &
                     (1u << (unsigned int)index)) != 0) {
                    visited = true;
                    break;
                }
            }
            if (visited) CompleteQuest(world, quest, message, messageCapacity);
            break;
        }
        case QUEST_VISIT_FIFTEEN_BUILDINGS:
            if (CountVisitedBuildings(world) >= 15)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_TRAVEL_ONE_THOUSAND:
            if (world->distanceTravelled >= 1000.0)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_ROB_FIVE_STORES:
            if (CountMaskBits(world->robbedStoreMask) +
                CountMaskBits(world->regionalRobbedMask) >= 5)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_OWN_THREE_RIDES:
            if (CountMaskBits(world->vehicleOwnershipMask) >= 3)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_OWN_ALL_WEAPONS:
            if (WorldInventoryCount(world, ITEM_BAT) > 0 &&
                WorldInventoryCount(world, ITEM_KNUCKLEBUSTERS) > 0 &&
                WorldInventoryCount(world, ITEM_PIPE_WRENCH) > 0 &&
                WorldInventoryCount(world, ITEM_POCKET_KNIFE) > 0) {
                CompleteQuest(world, quest, message, messageCapacity);
            }
            break;
        case QUEST_ATTEND_THREE_DAYS:
            if (world->schoolDaysCompleted >= 3)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_CARRY_THREE_MEALS:
            if (WorldInventoryCount(world, ITEM_FOOD) >= 3)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_SAVE_TWENTY_FIVE_HUNDRED:
            if (world->money >= 2500)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_BUY_LUXURY_CAR:
            if ((world->vehicleOwnershipMask &
                 (1u << VEHICLE_LUXURY_CAR)) != 0) {
                CompleteQuest(world, quest, message, messageCapacity);
            }
            break;
        case QUEST_TEXT_DEALER_THREE_TIMES:
            if (world->dealerTextCount >= 3)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_VISIT_THREE_TOWNS:
            if (CountMaskBits(world->visitedTownMask) >= 3)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_VISIT_REGIONAL_STORE:
            if (visitedRegionalStore)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_CROSS_RIVER_BRIDGE:
            if (WorldIsOnRiverBridge(world, player->position.x,
                                     player->position.z)) {
                CompleteQuest(world, quest, message, messageCapacity);
            }
            break;
        case QUEST_TRAVEL_FIVE_THOUSAND:
            if (world->distanceTravelled >= 5000.0)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_ROB_EIGHT_STORES:
            if (CountMaskBits(world->robbedStoreMask) +
                CountMaskBits(world->regionalRobbedMask) >= 8) {
                CompleteQuest(world, quest, message, messageCapacity);
            }
            break;
        case QUEST_OWN_FIVE_RIDES:
            if (CountMaskBits(world->vehicleOwnershipMask) >= 5)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_SAVE_FIVE_THOUSAND:
            if (world->money >= 5000)
                CompleteQuest(world, quest, message, messageCapacity);
            break;
        case QUEST_VISIT_ALL_TOWNS:
            if (CountMaskBits(world->visitedTownMask) >=
                WORLD_REGIONAL_TOWN_COUNT) {
                CompleteQuest(world, quest, message, messageCapacity);
            }
            break;
        default: break;
    }
}

static void SetGameMessage(char *message, size_t messageCapacity,
                           const char *text)
{
    snprintf(message, messageCapacity, "%s", text);
}

static bool IsStore(WorldBuildingKind kind)
{
    return kind == BUILDING_FOOD_SHOP || kind == BUILDING_VEHICLE_DEALERSHIP ||
           kind == BUILDING_WEAPON_SHOP || kind == BUILDING_GENERAL_STORE ||
           kind == BUILDING_SKETCHY_DEALER;
}

static int GetShopItems(WorldBuildingKind kind, ShopItem *items)
{
    switch (kind) {
        case BUILDING_FOOD_SHOP:
            items[0] = (ShopItem){ ITEM_FOOD, "Fresh meal", 15, false, VEHICLE_NONE };
            items[1] = (ShopItem){ ITEM_FOOD, "Market meal", 25, false, VEHICLE_NONE };
            return 2;
        case BUILDING_GENERAL_STORE:
            items[0] = (ShopItem){ ITEM_FOOD, "Packaged meal", 25, false, VEHICLE_NONE };
            items[1] = (ShopItem){ ITEM_MEDKIT, "First-aid kit", 45, false, VEHICLE_NONE };
            return 2;
        case BUILDING_WEAPON_SHOP:
            items[0] = (ShopItem){ ITEM_BAT, "Baseball bat", 120, false, VEHICLE_NONE };
            items[1] = (ShopItem){ ITEM_KNUCKLEBUSTERS, "Knuckle busters", 25, false, VEHICLE_NONE };
            items[2] = (ShopItem){ ITEM_PIPE_WRENCH, "Pipe wrench", 35, false, VEHICLE_NONE };
            items[3] = (ShopItem){ ITEM_POCKET_KNIFE, "Pocket knife", 60, false, VEHICLE_NONE };
            return 4;
        case BUILDING_VEHICLE_DEALERSHIP: {
            static const ShopItem rides[] = {
                { ITEM_NONE, "Compact car", 1000, true, VEHICLE_COMPACT_CAR },
                { ITEM_NONE, "City sedan", 2500, true, VEHICLE_SEDAN },
                { ITEM_NONE, "Sports car", 5000, true, VEHICLE_SPORTS_CAR },
                { ITEM_NONE, "Luxury car", 10000, true, VEHICLE_LUXURY_CAR },
                { ITEM_NONE, "Basic e-scooter", 250, true, VEHICLE_BASIC_SCOOTER },
                { ITEM_NONE, "City e-scooter", 500, true, VEHICLE_CITY_SCOOTER },
                { ITEM_NONE, "Pro e-scooter", 750, true, VEHICLE_PRO_SCOOTER },
                { ITEM_NONE, "Basic skateboard", 50, true, VEHICLE_BASIC_SKATEBOARD },
                { ITEM_NONE, "Street skateboard", 75, true, VEHICLE_STREET_SKATEBOARD },
                { ITEM_NONE, "Pro skateboard", 100, true, VEHICLE_PRO_SKATEBOARD }
            };
            memcpy(items, rides, sizeof(rides));
            return (int)(sizeof(rides) / sizeof(rides[0]));
        }
        case BUILDING_SKETCHY_DEALER:
            items[0] = (ShopItem){ ITEM_ROOF_KEY, "Universal roof key", 100, false, VEHICLE_NONE };
            items[1] = (ShopItem){ ITEM_VAPE_MILD, "Mild yart", 25, false, VEHICLE_NONE };
            items[2] = (ShopItem){ ITEM_VAPE_MEDIUM, "Medium yart", 65, false, VEHICLE_NONE };
            items[3] = (ShopItem){ ITEM_VAPE_STRONG, "Strong yart", 140, false, VEHICLE_NONE };
            items[4] = (ShopItem){ ITEM_KNUCKLEBUSTERS, "Knuckle busters", 25, false, VEHICLE_NONE };
            items[5] = (ShopItem){ ITEM_WHITE_POWDER, "Bag of white powder", 150, false, VEHICLE_NONE };
            return 6;
        default:
            return 0;
    }
}

static int FindNearestStore(const World *world, const Player *player,
                            float maxDistance)
{
    int nearest = -1;
    float closestDistance = maxDistance;
    for (int index = 0; index < world->buildingCount; index++) {
        const WorldBuilding *building = &world->buildings[index];
        if (!IsStore(building->kind)) continue;
        const float dx = fmaxf(fmaxf((float)building->originX -
            player->position.x, 0.0f), player->position.x -
            (float)(building->originX + building->size));
        const float dz = fmaxf(fmaxf((float)building->originZ -
            player->position.z, 0.0f), player->position.z -
            (float)(building->originZ + building->size));
        const float distance = sqrtf(dx * dx + dz * dz);
        if (distance < closestDistance) {
            closestDistance = distance;
            nearest = index;
        }
    }
    return nearest;
}

static bool IsInsideStore(const WorldBuilding *store, const Player *player)
{
    if (store == NULL || player == NULL || !IsStore(store->kind)) return false;
    const float roofY = (float)(store->baseHeight + store->stories * 4);
    return player->position.x >= (float)store->originX + 1.0f &&
           player->position.x < (float)(store->originX + store->size - 1) &&
           player->position.z >= (float)store->originZ + 1.0f &&
           player->position.z < (float)(store->originZ + store->size - 1) &&
           player->position.y >= (float)store->baseHeight + 1.0f &&
           player->position.y < roofY;
}

static int FindNearestParkedVehicle(const Player *player, float maxDistance)
{
    int nearest = -1;
    float closestDistanceSquared = maxDistance * maxDistance;
    for (int type = VEHICLE_COMPACT_CAR; type < VEHICLE_TYPE_COUNT; type++) {
        const ParkedVehicle *vehicle = &player->parkedVehicles[type];
        if (!vehicle->parked) continue;
        const float dx = player->position.x - vehicle->position.x;
        const float dz = player->position.z - vehicle->position.z;
        const float distanceSquared = dx * dx + dz * dz;
        if (distanceSquared < closestDistanceSquared) {
            closestDistanceSquared = distanceSquared;
            nearest = type;
        }
    }
    return nearest;
}

static void ParkCurrentVehicle(Player *player)
{
    if (!player->drivingVehicle || player->vehicleType <= VEHICLE_NONE ||
        player->vehicleType >= VEHICLE_TYPE_COUNT) return;
    ParkedVehicle *vehicle = &player->parkedVehicles[player->vehicleType];
    vehicle->parked = true;
    vehicle->position = player->position;
    vehicle->yaw = player->vehicleYaw;
    player->drivingVehicle = false;
}

static bool BuyShopItem(World *world, Player *player,
                        const WorldBuilding *shop, int itemIndex,
                        char *message, size_t messageCapacity)
{
    if (shop == NULL) return false;
    if (shop->size > 0 && IsStore(shop->kind) &&
        !IsInsideStore(shop, player)) {
        SetGameMessage(message, messageCapacity,
                       "You must be inside the store to buy this.");
        return false;
    }

    ShopItem items[12];
    const int itemCount = GetShopItems(shop->kind, items);
    if (itemIndex < 0 || itemIndex >= itemCount) return false;
    const ShopItem *item = &items[itemIndex];
    if (item->vehicle &&
        (world->vehicleOwnershipMask & (1u << item->vehicleType)) != 0) {
        ParkedVehicle *vehicle = &player->parkedVehicles[item->vehicleType];
        if (vehicle->parked) {
            player->position = vehicle->position;
            player->yaw = vehicle->yaw;
            player->vehicleYaw = vehicle->yaw;
            vehicle->parked = false;
            PlayerUpdateCamera(player);
        } else {
            player->vehicleYaw = player->yaw;
        }
        world->selectedVehicleType = item->vehicleType;
        player->vehicleType = item->vehicleType;
        player->drivingVehicle = true;
        SetGameMessage(message, messageCapacity,
                       "Ride selected. Press E to get off.");
        return true;
    }
    if (world->money < item->price) {
        snprintf(message, messageCapacity, "%s costs $%d; you have $%d.",
                 item->name, item->price, world->money);
        return false;
    }
    if (item->vehicle) {
        world->money -= item->price;
        world->vehicleOwnershipMask |= 1u << item->vehicleType;
        world->vehicleOwned = true;
        world->selectedVehicleType = item->vehicleType;
        player->vehicleType = item->vehicleType;
        player->drivingVehicle = true;
        player->vehicleYaw = player->yaw;
        snprintf(message, messageCapacity, "Bought %s for $%d.",
                 item->name, item->price);
        return true;
    }
    if (item->type == ITEM_ROOF_KEY &&
        WorldInventoryCount(world, ITEM_ROOF_KEY) > 0) {
        snprintf(message, messageCapacity, "You already own the universal key.");
        return false;
    }
    if (!WorldInventoryAdd(world, item->type, 1)) {
        snprintf(message, messageCapacity, "Inventory full. Clear a slot first.");
        return false;
    }
    world->money -= item->price;
    snprintf(message, messageCapacity, "Bought %s for $%d.",
             item->name, item->price);
    return true;
}

static bool IsVape(WorldItemType item)
{
    return item == ITEM_VAPE_MILD || item == ITEM_VAPE_MEDIUM ||
           item == ITEM_VAPE_STRONG;
}

static void StartHallucination(World *world, int tier, double durationMinutes)
{
    const bool active = world->hallucinationUntilMinutes >
                        world->elapsedGameMinutes;
    if (!active || tier >= world->hallucinationTier) {
        world->hallucinationTier = tier;
        const double until = world->elapsedGameMinutes + durationMinutes;
        if (until > world->hallucinationUntilMinutes) {
            world->hallucinationUntilMinutes = until;
        }
    } else {
        const double until = world->elapsedGameMinutes + durationMinutes;
        if (until > world->hallucinationUntilMinutes) {
            world->hallucinationUntilMinutes = until;
        }
    }
}

static void StartYartHallucination(World *world, WorldItemType yart)
{
    if (world->hallucinationTier > 1 &&
        world->hallucinationUntilMinutes > world->elapsedGameMinutes) {
        return;
    }
    const double duration = yart == ITEM_VAPE_STRONG ? 90.0 :
                            yart == ITEM_VAPE_MEDIUM ? 45.0 : 20.0;
    StartHallucination(world, 1, duration);
}

static void UseInventoryItem(World *world, int slotIndex,
                             WorldItemType *equippedVape,
                             char *message, size_t messageCapacity)
{
    if (slotIndex < 0 || slotIndex >= WORLD_INVENTORY_SLOTS) return;
    const WorldInventorySlot *slot = &world->inventory[slotIndex];
    if (slot->count == 0 || slot->item == ITEM_NONE) {
        SetGameMessage(message, messageCapacity, "That inventory slot is empty.");
        return;
    }

    switch (slot->item) {
        case ITEM_FOOD:
            if (world->health >= 100) {
                SetGameMessage(message, messageCapacity,
                               "You are already at full health.");
                return;
            }
            WorldInventoryRemove(world, ITEM_FOOD, 1);
            world->health += 40;
            if (world->health > 100) world->health = 100;
            SetGameMessage(message, messageCapacity,
                           "You ate a meal and recovered health.");
            break;
        case ITEM_MEDKIT:
            if (world->health >= 100) {
                SetGameMessage(message, messageCapacity,
                               "You are already at full health.");
                return;
            }
            WorldInventoryRemove(world, ITEM_MEDKIT, 1);
            world->health += 65;
            if (world->health > 100) world->health = 100;
            SetGameMessage(message, messageCapacity,
                           "First-aid kit used. Health restored.");
            break;
        case ITEM_BAT:
            SetGameMessage(message, messageCapacity, "Bat ready. Press F to swing.");
            break;
        case ITEM_ROOF_KEY:
            world->hasMasterKey = true;
            world->hasRoofKey = true;
            SetGameMessage(message, messageCapacity,
                           "Universal key ready. It opens locked doors.");
            break;
        case ITEM_VAPE_MILD:
        case ITEM_VAPE_MEDIUM:
        case ITEM_VAPE_STRONG:
            *equippedVape = slot->item;
            snprintf(message, messageCapacity, "%s equipped. Hold left mouse to use.",
                     inventoryItemNames[slot->item]);
            break;
        case ITEM_KNUCKLEBUSTERS:
            SetGameMessage(message, messageCapacity,
                           "Knuckle busters ready. Press F to swing.");
            break;
        case ITEM_PIPE_WRENCH:
            SetGameMessage(message, messageCapacity,
                           "Pipe wrench ready. Press F to swing.");
            break;
        case ITEM_POCKET_KNIFE:
            SetGameMessage(message, messageCapacity,
                           "Pocket knife ready. Press F to swing.");
            break;
        case ITEM_WHITE_POWDER:
            WorldInventoryRemove(world, ITEM_WHITE_POWDER, 1);
            StartHallucination(world, 2, 4.0 * 60.0);
            SetGameMessage(message, messageCapacity,
                           "broski u fried for 4 hours");
            break;
        default:
            SetGameMessage(message, messageCapacity,
                           "This item cannot be used right now.");
            break;
    }
}

static void UnequipYart(WorldItemType *equippedVape, float *inhaleTime,
                        float *hitTimer, bool *blockedUntilRelease,
                        char *message, size_t messageCapacity)
{
    if (*equippedVape == ITEM_NONE) {
        SetGameMessage(message, messageCapacity, "Nothing is equipped.");
        return;
    }

    *equippedVape = ITEM_NONE;
    *inhaleTime = 0.0f;
    *hitTimer = 0.0f;
    *blockedUntilRelease = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    SetGameMessage(message, messageCapacity, "Yart unequipped.");
}

static bool IsInsideBuilding(const WorldBuilding *building, const Player *player)
{
    return player->position.x >= building->originX + 1 &&
           player->position.x < building->originX + building->size - 1 &&
           player->position.z >= building->originZ + 1 &&
           player->position.z < building->originZ + building->size - 1;
}

static const WorldBuilding *FindOccupiedBuilding(const World *world,
                                                  const Player *player)
{
    for (int index = 0; index < world->buildingCount; index++) {
        const WorldBuilding *building = &world->buildings[index];
        const float roofY = (float)(building->baseHeight + building->stories * 4);
        if (IsInsideBuilding(building, player) &&
            player->position.y >= (float)building->baseHeight &&
            player->position.y <= roofY + 2.0f) {
            return building;
        }
    }
    return NULL;
}

static bool IsMovementInputActive(const Settings *settings)
{
    if (IsKeyDown(settings->forwardKey) || IsKeyDown(settings->backwardKey) ||
        IsKeyDown(settings->leftKey) || IsKeyDown(settings->rightKey)) {
        return true;
    }
    if (!IsGamepadAvailable(0)) return false;
    const float x = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X);
    const float y = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
    return fabsf(x) >= 0.2f || fabsf(y) >= 0.2f;
}

static bool IsInsideBuilding(const WorldBuilding *building,
                             const Player *player);

static void UpdateSchoolRecord(World *world)
{
    const int day = WorldGetSchoolDay(world);
    if (world->schoolDayRecord != day) {
        if (world->schoolDayRecord >= 0 &&
            world->schoolDayRecord % 2 == 0 &&
            world->schoolClassesAttended >= 4) {
            world->schoolDaysCompleted++;
        }
        world->schoolDayRecord = day;
        world->schoolClassesAttended = 0;
    }
}

static void EnforceSchoolArrival(World *world, Player *player,
                                 char *message, size_t messageCapacity)
{
    const double schoolStart = 9.0 * 60.0;
    const int day = WorldGetSchoolDay(world);
    if (!WorldIsSchoolDay(world) ||
        world->timeOfDayMinutes < schoolStart ||
        world->timeOfDayMinutes >= 10.0 * 60.0 ||
        world->schoolArrivalDay == day) return;

    for (int index = 0; index < world->buildingCount; index++) {
        const WorldBuilding *school = &world->buildings[index];
        if (school->kind != BUILDING_SCHOOL) continue;
        world->schoolArrivalDay = day;
        if (IsInsideBuilding(school, player)) return;
        player->position = (Vector3){
            (float)school->originX + (float)school->size / 2.0f + 0.5f,
            (float)school->baseHeight + 2.0f,
            (float)school->originZ + (float)school->size / 2.0f + 0.5f
        };
        player->verticalVelocity = 0.0f;
        PlayerUpdateCamera(player);
        snprintf(message, messageCapacity,
                 "It's 9 AM. You were sent to school for attendance.");
        return;
    }
}

static void StartCrime(World *world, const Player *player, bool rooftop)
{
    if (world->policeActive || world->crimeWarningTimer > 0.0f) return;
    float nearest = rooftop ? 80.0f : 34.0f;
    const WorldPedestrian *witness = NULL;
    for (int index = 0; index < WorldGetPedestrianCount(world); index++) {
        const WorldPedestrian *pedestrian = &world->pedestrians[index];
        const float dx = pedestrian->x - player->position.x;
        const float dz = pedestrian->z - player->position.z;
        const float distance = sqrtf(dx * dx + dz * dz);
        if (distance < nearest) {
            nearest = distance;
            witness = pedestrian;
        }
    }
    if (witness == NULL) return;

    world->crimeWitnessX = witness->x;
    world->crimeWitnessZ = witness->z;
    world->crimeWitnessRange = rooftop ? 80.0f : 34.0f;
    world->crimeWarningTimer = 3.5f;
}

static bool TryUseElevator(World *world, Player *player, char *message,
                           size_t messageCapacity)
{
    for (int index = 0; index < world->buildingCount; index++) {
        WorldBuilding *building = &world->buildings[index];
        if (building->stories < 2 || !IsInsideBuilding(building, player)) continue;
        const float liftX = (float)building->originX + building->size / 2.0f;
        const float liftZ = (float)building->originZ + building->size / 2.0f;
        if (fabsf(player->position.x - liftX) > 2.5f ||
            fabsf(player->position.z - liftZ) > 2.5f) continue;
        if (WorldIsDoorClosed(world, (int)floorf(player->position.x),
                              (int)floorf(player->position.z))) {
            SetGameMessage(message, messageCapacity,
                           "The elevator is behind a locked door.");
            return true;
        }

        const float floorHeight = 4.0f;
        const int currentFloor = (int)floorf((player->position.y -
            (float)building->baseHeight) / floorHeight + 0.25f);
        const int roofY = building->baseHeight + building->stories * (int)floorHeight;
        if (player->position.y >= (float)roofY - 1.0f) {
            player->position.y = (float)building->baseHeight + 1.0f;
            SetGameMessage(message, messageCapacity, "Elevator: ground floor.");
        } else if (currentFloor >= building->stories - 1) {
            if (building->roofAccessible && world->hasRoofKey) {
                player->position.y = (float)roofY + 1.0f;
                world->visitedRoof = true;
                SetGameMessage(message, messageCapacity, "Rooftop access granted.");
            } else if (building->roofAccessible) {
                SetGameMessage(message, messageCapacity,
                               "Rooftop door needs a key from The Plug.");
            } else {
                player->position.y = (float)building->baseHeight + 1.0f;
                SetGameMessage(message, messageCapacity, "Elevator: ground floor.");
            }
        } else {
            const int nextFloor = currentFloor + 1;
            player->position.y = (float)building->baseHeight +
                                 nextFloor * floorHeight + 1.0f;
            SetGameMessage(message, messageCapacity,
                           TextFormat("Elevator: floor %d of %d.",
                                      nextFloor + 1, building->stories));
        }
        player->verticalVelocity = 0.0f;
        PlayerUpdateCamera(player);
        return true;
    }
    return false;
}

static void HandleInteraction(World *world, Player *player, char *message,
                              size_t messageCapacity)
{
    if (player->drivingVehicle) {
        ParkCurrentVehicle(player);
        SetGameMessage(message, messageCapacity, "You left your vehicle.");
        return;
    }
    UpdateSchoolRecord(world);
    for (int index = 0; index < world->buildingCount; index++) {
        const WorldBuilding *building = &world->buildings[index];
        if (building->kind != BUILDING_SCHOOL) continue;
        if (!IsInsideBuilding(building, player)) {
            const float dx = fmaxf(fmaxf((float)building->originX -
                player->position.x, 0.0f), player->position.x -
                (float)(building->originX + building->size));
            const float dz = fmaxf(fmaxf((float)building->originZ -
                player->position.z, 0.0f), player->position.z -
                (float)(building->originZ + building->size));
            if (dx * dx + dz * dz < 25.0f) {
                SetGameMessage(message, messageCapacity,
                               "Enter the school to attend your classes.");
                return;
            }
            continue;
        }
        if (!WorldIsSchoolDay(world)) {
            SetGameMessage(message, messageCapacity,
                           "No classes today. School is every other day.");
            return;
        }
        const int classIndex = WorldGetSchoolClass(world);
        if (classIndex < 0) {
            SetGameMessage(message, messageCapacity,
                           "Classes run from 8 AM until noon.");
            return;
        }
        if (WorldTeacherIsLooking(world)) {
            SetGameMessage(message, messageCapacity,
                           "The teacher is looking. Wait for a chance to sneak out.");
            return;
        }
        if (classIndex < world->schoolClassesAttended) {
            SetGameMessage(message, messageCapacity,
                           "You already attended this class.");
            return;
        }
        if (classIndex > world->schoolClassesAttended) {
            SetGameMessage(message, messageCapacity,
                           "You missed an earlier class. Attend classes in order.");
            return;
        }
        world->schoolClassesAttended++;
        snprintf(message, messageCapacity,
                 "You slipped out during %s. Class %d of 4 attended.",
                 schoolClassNames[classIndex], world->schoolClassesAttended);
        return;
    }
    if (TryUseElevator(world, player, message, messageCapacity)) return;

    const int hour = (int)(world->timeOfDayMinutes / 60.0);
    if (world->generatorVersion >= 4 &&
        fabsf(player->position.x - (float)world->homeX) < 3.5f &&
        fabsf(player->position.z - (float)world->homeZ) < 3.5f) {
        if (hour >= 20 || hour < 6) {
            double sleepMinutes = fmod(6.0 * 60.0 - world->timeOfDayMinutes +
                                      24.0 * 60.0, 24.0 * 60.0);
            if (sleepMinutes < 1.0) sleepMinutes = 24.0 * 60.0;
            world->elapsedGameMinutes += sleepMinutes;
            world->timeOfDayMinutes = 6.0 * 60.0;
            world->health = 100;
            world->sleptAtHome = true;
            UpdateSchoolRecord(world);
            SetGameMessage(message, messageCapacity,
                           "You slept safely at home. Health restored.");
        } else {
            SetGameMessage(message, messageCapacity,
                           "You can sleep at home after 8 PM.");
        }
        return;
    }

    SetGameMessage(message, messageCapacity,
                   "Nothing to use here. E opens your inventory.");
}

static bool GetInteractionPrompt(const World *world, const Player *player,
                                 char *prompt, size_t promptCapacity)
{
    if (player->drivingVehicle) {
        snprintf(prompt, promptCapacity, "E: exit vehicle");
        return true;
    }
    if (FindNearestParkedVehicle(player, 2.5f) >= 0) {
        snprintf(prompt, promptCapacity, "E: enter parked vehicle");
        return true;
    }
    if (world->dealerArrived) {
        const float dx = player->position.x - world->dealerMeetX;
        const float dz = player->position.z - world->dealerMeetZ;
        if (dx * dx + dz * dz <= 3.5f * 3.5f) {
            snprintf(prompt, promptCapacity, "E: browse The Plug's wares");
            return true;
        }
    }

    for (int index = 0; index < world->buildingCount; index++) {
        const WorldBuilding *building = &world->buildings[index];
        if (building->kind == BUILDING_SCHOOL) {
            if (IsInsideBuilding(building, player)) {
                const int classIndex = WorldGetSchoolClass(world);
                if (WorldIsSchoolDay(world) && classIndex >= 0 &&
                    classIndex < 4 &&
                    world->schoolClassesAttended <= classIndex) {
                    snprintf(prompt, promptCapacity,
                             "E: sneak out of %s (teacher must look away)",
                             schoolClassNames[classIndex]);
                } else {
                    snprintf(prompt, promptCapacity, "E: check school schedule");
                }
                return true;
            }
            const float dx = fmaxf(fmaxf((float)building->originX -
                player->position.x, 0.0f), player->position.x -
                (float)(building->originX + building->size));
            const float dz = fmaxf(fmaxf((float)building->originZ -
                player->position.z, 0.0f), player->position.z -
                (float)(building->originZ + building->size));
            if (dx * dx + dz * dz < 25.0f) {
                snprintf(prompt, promptCapacity, "E: school schedule");
                return true;
            }
        }
        if (building->stories > 1 && IsInsideBuilding(building, player)) {
            const float liftX = (float)building->originX + building->size / 2.0f;
            const float liftZ = (float)building->originZ + building->size / 2.0f;
            if (fabsf(player->position.x - liftX) <= 2.5f &&
                fabsf(player->position.z - liftZ) <= 2.5f) {
                snprintf(prompt, promptCapacity, "E: use elevator");
                return true;
            }
        }
    }

    if (world->generatorVersion >= 4 &&
        fabsf(player->position.x - (float)world->homeX) < 3.5f &&
        fabsf(player->position.z - (float)world->homeZ) < 3.5f) {
        const int hour = (int)(world->timeOfDayMinutes / 60.0);
        snprintf(prompt, promptCapacity, hour >= 20 || hour < 6 ?
                 "E: sleep at home" : "E: home (sleep after 8 PM)");
        return true;
    }

    const int nearest = FindNearestStore(world, player, 5.0f);
    if (nearest < 0) return false;
    if (!IsInsideStore(&world->buildings[nearest], player)) {
        snprintf(prompt, promptCapacity, "Enter the store to browse");
        return true;
    }
    snprintf(prompt, promptCapacity, "E: browse %s menu",
             world->buildings[nearest].kind == BUILDING_SKETCHY_DEALER ?
             "The Plug" : "store");
    return true;
}

static void DrawInteractionPrompt(const World *world, const Player *player)
{
    char prompt[128];
    if (!GetInteractionPrompt(world, player, prompt, sizeof(prompt))) return;
    const int fontSize = 18;
    const int textWidth = MeasureText(prompt, fontSize);
    const int x = (GetScreenWidth() - textWidth) / 2;
    const int y = GetScreenHeight() / 2 + 28;
    DrawRectangleRounded((Rectangle){ (float)x - 12.0f, (float)y - 5.0f,
                                      (float)textWidth + 24.0f, 32.0f },
                         0.18f, 8, (Color){ 10, 17, 24, 215 });
    DrawText(prompt, x, y, fontSize, GOLD);
}

static WorldItemType GetMeleeWeapon(const World *world)
{
    if (WorldInventoryCount(world, ITEM_BAT) > 0) return ITEM_BAT;
    if (WorldInventoryCount(world, ITEM_POCKET_KNIFE) > 0) return ITEM_POCKET_KNIFE;
    if (WorldInventoryCount(world, ITEM_PIPE_WRENCH) > 0) return ITEM_PIPE_WRENCH;
    if (WorldInventoryCount(world, ITEM_KNUCKLEBUSTERS) > 0) {
        return ITEM_KNUCKLEBUSTERS;
    }
    return ITEM_NONE;
}

static void HandlePunch(World *world, const Player *player, char *message,
                        size_t messageCapacity)
{
    const WorldItemType weapon = GetMeleeWeapon(world);
    const float forwardX = sinf(player->yaw);
    const float forwardZ = cosf(player->yaw);
    for (int index = 0; index < world->buildingCount; index++) {
        const WorldBuilding *building = &world->buildings[index];
        if (building->kind != BUILDING_FOOD_SHOP &&
            building->kind != BUILDING_WEAPON_SHOP &&
            building->kind != BUILDING_GENERAL_STORE) continue;
        if (!IsInsideBuilding(building, player)) continue;

        const float registerX = (float)(building->originX + building->size - 3);
        const float registerZ = (float)(building->originZ + 2);
        if (fabsf(player->position.x - registerX) > 2.5f ||
            fabsf(player->position.z - registerZ) > 2.5f) continue;
        if (index >= WORLD_MAX_BUILDINGS) continue;
        const uint32_t mask = 1u << (unsigned int)(index < 32 ? index :
                                                   index - 32);
        uint32_t *robbedMask = index < 32 ? &world->robbedStoreMask :
                                             &world->regionalRobbedMask;
        if ((*robbedMask & mask) != 0) {
            SetGameMessage(message, messageCapacity,
                           "This cash register has already been emptied.");
        } else {
            *robbedMask |= mask;
            const int cash = GetRandomValue(75, 150);
            world->money += cash;
            snprintf(message, messageCapacity,
                     "Cash register hit: +$%d. Someone may have seen you.", cash);
            StartCrime(world, player, false);
        }
        return;
    }

    int target = -1;
    float targetDistance = 2.8f * 2.8f;
    for (int index = 0; index < WorldGetPedestrianCount(world); index++) {
        const WorldPedestrian *pedestrian = &world->pedestrians[index];
        if (pedestrian->downTimer > 0.0f) continue;
        const float dx = pedestrian->x - player->position.x;
        const float dz = pedestrian->z - player->position.z;
        const float distance = dx * dx + dz * dz;
        if (distance > targetDistance ||
            (dx * forwardX + dz * forwardZ) <= 0.2f) continue;
        target = index;
        targetDistance = distance;
    }
    if (target >= 0) {
        WorldPedestrian *pedestrian = &world->pedestrians[target];
        const int damage = weapon == ITEM_BAT ? GetRandomValue(40, 50) :
                           weapon == ITEM_POCKET_KNIFE ? GetRandomValue(25, 35) :
                           weapon == ITEM_PIPE_WRENCH ? GetRandomValue(20, 27) :
                           weapon == ITEM_KNUCKLEBUSTERS ? GetRandomValue(15, 20) :
                           GetRandomValue(5, 10);
        pedestrian->health -= damage;
        if (pedestrian->health <= 0) {
            pedestrian->health = 0;
            pedestrian->downTimer = 8.0f;
        }
        snprintf(message, messageCapacity,
                 "%s hit for %d damage. Assault reported.",
                 weapon == ITEM_BAT ? "Bat" :
                 weapon == ITEM_POCKET_KNIFE ? "Pocket knife" :
                 weapon == ITEM_PIPE_WRENCH ? "Pipe wrench" :
                 weapon == ITEM_KNUCKLEBUSTERS ? "Knuckle busters" : "Punch",
                 damage);
        StartCrime(world, player, false);
        return;
    }
    SetGameMessage(message, messageCapacity,
                   weapon == ITEM_BAT ? "You swing the bat." :
                   weapon == ITEM_POCKET_KNIFE ? "You swing your pocket knife." :
                   weapon == ITEM_PIPE_WRENCH ? "You swing your pipe wrench." :
                   weapon == ITEM_KNUCKLEBUSTERS ?
                       "You swing your knuckle busters." :
                       "You throw a punch.");
}

static void UpdatePolice(World *world, const Player *player, float deltaTime,
                         char *message, size_t messageCapacity, bool *arrested)
{
    *arrested = false;
    if (world->crimeWarningTimer > 0.0f) {
        const float dx = player->position.x - world->crimeWitnessX;
        const float dz = player->position.z - world->crimeWitnessZ;
        if (sqrtf(dx * dx + dz * dz) > world->crimeWitnessRange) {
            world->crimeWarningTimer = 0.0f;
            SetGameMessage(message, messageCapacity,
                           "You escaped the witness's sight.");
        } else {
            world->crimeWarningTimer -= deltaTime;
            if (world->crimeWarningTimer <= 0.0f) {
                world->crimeWarningTimer = 0.0f;
                world->policeActive = true;
                world->policeResponseTimer = 8.0f;
                world->policeChaseTimer = 0.0f;
                world->policeX = (float)(CITY_START + 3);
                world->policeZ = (float)(CITY_START + 3);
                SetGameMessage(message, messageCapacity,
                               "Police called. You have time to get away!");
            }
        }
    } else if (world->policeActive) {
        if (world->policeResponseTimer > 0.0f) {
            world->policeResponseTimer -= deltaTime;
        } else {
            world->policeChaseTimer += deltaTime;
            if (world->policeChaseTimer >= 45.0f) {
                world->policeActive = false;
                world->policeResponseTimer = 0.0f;
                world->policeChaseTimer = 0.0f;
                SetGameMessage(message, messageCapacity,
                               "Police gave up the chase.");
                return;
            }
            const float dx = player->position.x - world->policeX;
            const float dz = player->position.z - world->policeZ;
            const float distance = sqrtf(dx * dx + dz * dz);
            if (distance <= 3.0f) {
                *arrested = true;
            } else if (distance > 0.0f) {
                const float advance = fminf(distance, 13.0f * deltaTime);
                world->policeX += dx / distance * advance;
                world->policeZ += dz / distance * advance;
            }
        }
    }
}

static void HandleArrest(World *world, Player *player, char *message,
                         size_t messageCapacity)
{
    world->money -= world->money / 4;
    world->health = 100;
    world->crimeWarningTimer = 0.0f;
    world->policeResponseTimer = 0.0f;
    world->policeChaseTimer = 0.0f;
    world->policeActive = false;
    ParkCurrentVehicle(player);
    player->position = (Vector3){ (float)world->homeX + 0.5f,
                                  (float)world->homeY,
                                  (float)world->homeZ + 0.5f };
    player->verticalVelocity = 0.0f;
    PlayerUpdateCamera(player);
    SetGameMessage(message, messageCapacity,
                   "Arrested. You lost 25% of your money and were taken home.");
}

static void HandleDeath(World *world, Player *player, char *message,
                        size_t messageCapacity)
{
    world->money -= world->money / 10;
    world->health = 100;
    ParkCurrentVehicle(player);
    player->position = (Vector3){ (float)world->homeX + 0.5f,
                                  (float)world->homeY,
                                  (float)world->homeZ + 0.5f };
    player->verticalVelocity = 0.0f;
    PlayerUpdateCamera(player);
    SetGameMessage(message, messageCapacity,
                   "You died. Lost 10% of your money and woke at home.");
}

static void DrawDeathScreen(float remaining)
{
    const unsigned char alpha = (unsigned char)(190.0f +
        55.0f * fminf(1.0f, remaining / 0.8f));
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                  (Color){ 9, 12, 17, alpha });
    DrawCenteredText("YOU DIED", GetScreenHeight() / 2 - 60, 48,
                     (Color){ 224, 67, 63, 255 });
    DrawCenteredText("10% of your money was lost.",
                     GetScreenHeight() / 2 + 8, 22, RAYWHITE);
    DrawCenteredText("You woke up at home.",
                     GetScreenHeight() / 2 + 48, 18, LIGHTGRAY);
}

static void DrawVehicleModel(Vector3 position, int vehicleType, float yaw)
{
    rlPushMatrix();
    rlTranslatef(position.x, position.y, position.z);
    rlRotatef(yaw * RAD2DEG, 0.0f, 1.0f, 0.0f);
    if (vehicleType >= VEHICLE_BASIC_SKATEBOARD) {
        DrawCube((Vector3){ 0.0f, 0.12f, 0.0f },
                 0.38f, 0.12f, 1.05f,
                 vehicleType == VEHICLE_PRO_SKATEBOARD ?
                 (Color){ 178, 61, 190, 255 } : (Color){ 205, 157, 72, 255 });
        for (int side = -1; side <= 1; side += 2) {
            DrawCylinder((Vector3){ (float)side * 0.2f, 0.08f, 0.0f },
                        0.07f, 0.07f, 0.1f, 6, DARKGRAY);
        }
        rlPopMatrix();
        return;
    }
    if (vehicleType >= VEHICLE_BASIC_SCOOTER) {
        DrawCube((Vector3){ 0.0f, 0.22f, 0.0f },
                 0.48f, 0.18f, 1.0f, (Color){ 54, 145, 167, 255 });
        DrawCylinder((Vector3){ 0.0f, 0.65f, 0.38f },
                     0.035f, 0.035f, 0.85f, 6, DARKGRAY);
        DrawCube((Vector3){ 0.0f, 1.1f, 0.38f },
                 0.56f, 0.08f, 0.1f, DARKGRAY);
        rlPopMatrix();
        return;
    }
    const Color bodyColor = vehicleType == VEHICLE_LUXURY_CAR ?
                           (Color){ 40, 45, 59, 255 } :
                           vehicleType == VEHICLE_SPORTS_CAR ?
                           (Color){ 178, 39, 43, 255 } :
                           vehicleType == VEHICLE_SEDAN ?
                           (Color){ 75, 135, 82, 255 } :
                           (Color){ 42, 105, 173, 255 };
    DrawCube((Vector3){ 0.0f, 0.42f, 0.0f },
             1.55f, 0.72f, 2.8f, bodyColor);
    DrawCube((Vector3){ 0.0f, 0.88f, 0.0f },
             1.15f, 0.38f, 1.4f, (Color){ 170, 205, 217, 255 });
    rlPopMatrix();
}

static void DrawPlayerVehicle(const Player *player)
{
    for (int type = VEHICLE_COMPACT_CAR; type < VEHICLE_TYPE_COUNT; type++) {
        const ParkedVehicle *vehicle = &player->parkedVehicles[type];
        if (vehicle->parked) {
            DrawVehicleModel(vehicle->position, type, vehicle->yaw);
        }
    }
    if (player->drivingVehicle) {
        DrawVehicleModel(player->position, player->vehicleType,
                         player->vehicleYaw);
    }
}

static float GetDaylight(const World *world)
{
    const float hour = (float)(world->timeOfDayMinutes / 60.0);
    float daylight = sinf((hour - 6.0f) * PI / 12.0f);
    if (daylight < 0.0f) daylight = 0.0f;
    return daylight;
}

static Color BlendColor(Color first, Color second, float amount)
{
    if (amount < 0.0f) amount = 0.0f;
    if (amount > 1.0f) amount = 1.0f;
    return (Color){
        (unsigned char)((float)first.r + ((float)second.r - first.r) * amount),
        (unsigned char)((float)first.g + ((float)second.g - first.g) * amount),
        (unsigned char)((float)first.b + ((float)second.b - first.b) * amount),
        255
    };
}

static const char *GetWeatherName(WorldWeather weather)
{
    switch (weather) {
        case WEATHER_CLOUDY: return "CLOUDY";
        case WEATHER_RAIN: return "RAIN";
        default: return "CLEAR";
    }
}

static unsigned int CloudHash(unsigned int value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

static Color GetSkyColor(const World *world)
{
    const Color night = { 34, 45, 66, 255 };
    const Color day = { 137, 183, 213, 255 };
    Color sky = BlendColor(night, day, GetDaylight(world));
    const WorldWeather weather = WorldGetWeather(world);
    if (weather == WEATHER_CLOUDY) sky = BlendColor(sky, (Color){ 108, 119, 132, 255 }, 0.45f);
    if (weather == WEATHER_RAIN) sky = BlendColor(sky, (Color){ 70, 83, 101, 255 }, 0.62f);
    return sky;
}

static void DrawClouds(const World *world, int quality)
{
    static const int cloudCounts[] = { 40, 80, 120 };
    const int count = cloudCounts[quality < 0 || quality > 2 ? 0 : quality];
    const float width = (float)WorldGetWidth(world);
    const unsigned int depth = (unsigned int)WorldGetDepth(world);
    const WorldWeather weather = WorldGetWeather(world);
    const Color cloudColor = (weather == WEATHER_RAIN) ?
                             (Color){ 153, 162, 172, 220 } :
                             (Color){ 220, 228, 233, 220 };

    for (int index = 0; index < count; index++) {
        const unsigned int hash = CloudHash((unsigned int)world->seed +
                                            (unsigned int)index * 0x9e3779b9u);
        const float baseX = (float)(hash % (unsigned int)WorldGetWidth(world));
        const float z = (float)((hash >> 12) % depth);
        float x = fmodf(baseX + (float)world->elapsedGameMinutes * 0.0008f, width);
        if (x < 0.0f) x += width;
        const float y = 70.0f + (float)((hash >> 24) % 4u);
        const Vector3 cloud = { x, y, z };
        DrawCube((Vector3){ cloud.x, cloud.y, cloud.z },
                 5.2f, 1.5f, 2.5f, cloudColor);
        DrawCube((Vector3){ cloud.x - 1.2f, cloud.y + 0.65f, cloud.z },
                 2.8f, 1.1f, 2.2f, cloudColor);
        DrawCube((Vector3){ cloud.x + 1.4f, cloud.y + 0.45f,
                            cloud.z + 0.15f },
                 2.5f, 1.0f, 2.0f, cloudColor);
    }
}

static void DrawRain(int quality)
{
    static const int dropCounts[] = { 12, 24, 40 };
    const int count = dropCounts[quality < 0 || quality > 2 ? 0 : quality];
    const int width = GetScreenWidth();
    const int height = GetScreenHeight();
    const int drift = (int)(GetTime() * 110.0);
    for (int index = 0; index < count; index++) {
        const int x = (index * 73 + drift) % width;
        const int y = (index * 109 + drift * 2) % height;
        DrawLine(x, y, x - 5, y + 13, (Color){ 190, 215, 240, 110 });
    }
}

static void DrawGameTime(const World *world)
{
    int totalMinutes = (int)world->timeOfDayMinutes % (24 * 60);
    if (totalMinutes < 0) totalMinutes += 24 * 60;
    DrawRectangleRounded((Rectangle){ (float)GetScreenWidth() - 230.0f, 14.0f,
                                      216.0f, 38.0f }, 0.2f, 8,
                         (Color){ 12, 18, 24, 190 });
    DrawText(TextFormat("%02d:%02d  %s", totalMinutes / 60,
                        totalMinutes % 60, GetWeatherName(WorldGetWeather(world))),
             GetScreenWidth() - 216, 24, 17, RAYWHITE);
}

static void DrawQuestOverlay(const World *world)
{
    if (world->generatorVersion < 4 || world->activeQuest < 0 ||
        world->activeQuest >= CITY_QUEST_COUNT) return;
    const QuestDefinition *quest = &cityQuests[world->activeQuest];
    DrawRectangleRounded((Rectangle){ 12.0f, 142.0f, 330.0f, 60.0f },
                         0.1f, 8, (Color){ 12, 18, 24, 205 });
    DrawText(TextFormat("ACTIVE: %s", quest->name), 24, 150, 15, RAYWHITE);
    DrawText(TextFormat("Reward $%d  |  G: quest menu", quest->reward),
             24, 174, 14, GOLD);
}

static void DrawQuestKeyHint(void)
{
    const unsigned char alpha = (unsigned char)(110.0f +
        145.0f * (0.5f + 0.5f * sinf((float)GetTime() * 5.0f)));
    const char *hint = "G - Open quest menu";
    const int width = MeasureText(hint, 20);
    const float x = ((float)GetScreenWidth() - (float)width) * 0.5f - 18.0f;
    const float y = (float)GetScreenHeight() - 112.0f;
    DrawRectangleRounded((Rectangle){ x, y, (float)width + 36.0f, 42.0f },
                         0.2f, 8, (Color){ 12, 18, 24, 205 });
    DrawText(hint, (int)(x + 18.0f), (int)(y + 10.0f), 20,
             (Color){ 255, 224, 145, alpha });
}

static bool DrawQuestMenu(const World *world)
{
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                  (Color){ 0, 0, 0, 175 });
    const Rectangle panel = { (float)GetScreenWidth() / 2.0f - 300.0f,
                              (float)GetScreenHeight() / 2.0f - 190.0f,
                              600.0f, 380.0f };
    DrawRectangleRounded(panel, 0.08f, 10, (Color){ 27, 40, 51, 250 });
    DrawCenteredText("QUESTS", (int)panel.y + 28, 30, RAYWHITE);
    if (world->activeQuest >= 0 && world->activeQuest < CITY_QUEST_COUNT) {
        DrawCenteredText("Current objective", (int)panel.y + 92, 18, LIGHTGRAY);
        DrawCenteredText(cityQuests[world->activeQuest].name,
                         (int)panel.y + 124, 24, GOLD);
        DrawCenteredText(TextFormat("Reward: $%d",
            cityQuests[world->activeQuest].reward), (int)panel.y + 166, 19, GREEN);
        if (Button((Rectangle){ (float)GetScreenWidth() / 2.0f - 120.0f,
                                panel.y + 210.0f, 240.0f, 42.0f },
                   "Skip this quest")) {
            return true;
        }
    } else if (world->questStage < CITY_QUEST_COUNT) {
        DrawCenteredText("New objective unlocked", (int)panel.y + 92, 18, LIGHTGRAY);
        DrawCenteredText(cityQuests[world->questStage].name,
                         (int)panel.y + 124, 24, GOLD);
        DrawCenteredText(TextFormat("Reward: $%d",
            cityQuests[world->questStage].reward), (int)panel.y + 166, 19, GREEN);
        if (world->questCooldownRemaining > 0.0f) {
            DrawCenteredText(TextFormat("Next quest in %d seconds",
                (int)ceilf(world->questCooldownRemaining)),
                (int)panel.y + 210, 18, GOLD);
        } else {
            DrawCenteredText("Press ENTER to accept", (int)panel.y + 210, 18, RAYWHITE);
        }
    } else {
        DrawCenteredText("All city quests complete!",
                         (int)panel.y + 130, 23, GREEN);
    }
    DrawCenteredText("Only the next quest unlocks after this one is finished.",
                     (int)panel.y + 320, 15, LIGHTGRAY);
    DrawCenteredText("Press G to close", (int)panel.y + 350, 14, GRAY);
    return false;
}

static void DrawHealthHud(const World *world)
{
    const float x = (float)GetScreenWidth() - 244.0f;
    DrawRectangleRounded((Rectangle){ x, 105.0f, 230.0f, 26.0f },
                         0.2f, 8, (Color){ 12, 18, 24, 210 });
    DrawRectangleRounded((Rectangle){ x + 4.0f, 109.0f,
        2.22f * (float)world->health, 18.0f }, 0.2f, 8,
        world->health > 30 ? (Color){ 62, 190, 105, 255 } :
                             (Color){ 220, 65, 55, 255 });
    DrawText(TextFormat("HEALTH %d / 100", world->health),
             (int)x + 6, 135, 14, RAYWHITE);
}

static void DrawSchoolHud(const World *world)
{
    if (world->generatorVersion < 5) return;
    const int classIndex = WorldGetSchoolClass(world);
    const char *status;
    if (!WorldIsSchoolDay(world)) {
        status = "No classes today";
    } else if (classIndex >= 0 && classIndex < 4) {
        status = TextFormat("%s %d/4  |  attended %d/4",
                            schoolClassNames[classIndex], classIndex + 1,
                            world->schoolClassesAttended);
    } else {
        status = TextFormat("School day: attended %d/4 classes",
                            world->schoolClassesAttended);
    }
    const int width = 342;
    const int x = GetScreenWidth() - width - 14;
    DrawRectangleRounded((Rectangle){ (float)x, 157.0f, (float)width, 34.0f },
                         0.15f, 8, (Color){ 12, 18, 24, 190 });
    DrawText(status, x + 10, 166, 15,
             WorldIsSchoolDay(world) && world->schoolClassesAttended < 4 ?
             GOLD : LIGHTGRAY);
}

static void DrawCityHud(const World *world, const char *message, double messageUntil)
{
    if (world->generatorVersion < 4) return;
    DrawRectangleRounded((Rectangle){ (float)GetScreenWidth() - 230.0f, 58.0f,
                                      216.0f, 36.0f }, 0.2f, 8,
                         (Color){ 12, 18, 24, 190 });
    DrawText(TextFormat("MONEY  $%d", world->money),
             GetScreenWidth() - 216, 67, 18, GOLD);
    if (message[0] != '\0' && GetTime() < messageUntil) {
        const int textWidth = MeasureText(message, 18);
        DrawRectangleRounded((Rectangle){
            (float)GetScreenWidth() / 2.0f - (float)textWidth / 2.0f - 18.0f,
            (float)GetScreenHeight() - 62.0f,
            (float)textWidth + 36.0f, 42.0f
        }, 0.2f, 8, (Color){ 12, 18, 24, 220 });
        DrawText(message, (GetScreenWidth() - textWidth) / 2,
                 GetScreenHeight() - 50, 18, RAYWHITE);
    }
}

static void DrawShopMenu(const World *world, WorldBuildingKind shopKind,
                         int selection)
{
    ShopItem items[12];
    const int itemCount = GetShopItems(shopKind, items);
    if (itemCount <= 0) return;
    const float panelHeight = 120.0f + (float)itemCount * 43.0f + 48.0f;
    const Rectangle panel = { (float)GetScreenWidth() / 2.0f - 285.0f,
                              (float)GetScreenHeight() / 2.0f - panelHeight / 2.0f,
                              570.0f, panelHeight };
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                  (Color){ 0, 0, 0, 180 });
    DrawRectangleRounded(panel, 0.06f, 10, (Color){ 26, 39, 49, 250 });
    const char *shopTitle = shopKind == BUILDING_SKETCHY_DEALER ?
                            "THE PLUG" :
                            shopKind == BUILDING_VEHICLE_DEALERSHIP ?
                            "METRO MOTORS" : "STORE";
    DrawCenteredText(shopTitle, (int)panel.y + 20, 28, GOLD);
    DrawCenteredText(TextFormat("Your money: $%d", world->money),
                     (int)panel.y + 62, 18, RAYWHITE);
    for (int index = 0; index < itemCount; index++) {
        const int rowY = (int)panel.y + 100 + index * 43;
        const Rectangle row = { panel.x + 34.0f, (float)rowY,
                                panel.width - 68.0f, 37.0f };
        DrawRectangleRounded(row, 0.16f, 8, index == selection ?
                             (Color){ 64, 101, 116, 255 } :
                             (Color){ 39, 55, 66, 255 });
        DrawText(items[index].name, (int)row.x + 16, rowY + 10, 18, RAYWHITE);
        const bool ownedRide = items[index].vehicle &&
            (world->vehicleOwnershipMask & (1u << items[index].vehicleType)) != 0;
        const char *price = ownedRide ? "OWNED" :
                            TextFormat("$%d", items[index].price);
        const int priceWidth = MeasureText(price, 16);
        DrawText(price, (int)(row.x + row.width - 18.0f - priceWidth),
                 rowY + 10, 16, GOLD);
    }
    DrawCenteredText(items[0].vehicle ?
                     "UP/DOWN select   ENTER buy/select ride   E close" :
                     "UP/DOWN select   ENTER buy   E close",
                     (int)(panel.y + panel.height - 34.0f), 14, LIGHTGRAY);
}

static bool DrawInventoryMenu(const World *world, int selection)
{
    const Rectangle panel = { (float)GetScreenWidth() / 2.0f - 285.0f,
                              (float)GetScreenHeight() / 2.0f - 235.0f,
                              570.0f, 470.0f };
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                  (Color){ 0, 0, 0, 180 });
    DrawRectangleRounded(panel, 0.06f, 10, (Color){ 26, 39, 49, 250 });
    DrawCenteredText("INVENTORY", (int)panel.y + 22, 28, RAYWHITE);
    for (int index = 0; index < WORLD_INVENTORY_SLOTS; index++) {
        const int column = index % 2;
        const int rowIndex = index / 2;
        const int x = (int)panel.x + 30 + column * 270;
        const int y = (int)panel.y + 68 + rowIndex * 56;
        const WorldInventorySlot *slot = &world->inventory[index];
        const Rectangle bounds = { (float)x, (float)y, 250.0f, 50.0f };
        DrawRectangleRounded(bounds, 0.16f, 8, index == selection ?
                             (Color){ 64, 101, 116, 255 } :
                             (Color){ 39, 55, 66, 255 });
        DrawText(TextFormat("%02d  %s", index + 1,
                 inventoryItemNames[slot->item]), x + 12, y + 7, 17, RAYWHITE);
        DrawText(slot->count > 0 ? TextFormat("x%u", slot->count) : "empty",
                 x + 12, y + 29, 14, LIGHTGRAY);
    }
    const bool unequip = Button((Rectangle){ panel.x + 185.0f,
        panel.y + 350.0f, 200.0f, 36.0f }, "Unequip");
    DrawCenteredText("ENTER use/equip   U unequip   E or ESC close   C map",
                     (int)panel.y + 393, 14, LIGHTGRAY);
    DrawCenteredText("Food: H   Bat: F   Yart: hold left mouse",
                     (int)panel.y + 420, 14, GOLD);
    return unequip;
}

static bool DrawPhoneMap(const World *world, const Player *player)
{
    const float mapSize = fminf((float)GetScreenWidth() - 100.0f,
                                (float)GetScreenHeight() - 130.0f);
    const float size = fminf(mapSize, 470.0f);
    const float left = ((float)GetScreenWidth() - size) * 0.5f;
    const float top = ((float)GetScreenHeight() - size) * 0.5f - 12.0f;
    const float scale = size / (float)WorldGetWidth(world);
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                  (Color){ 0, 0, 0, 170 });
    DrawRectangleRounded((Rectangle){ left - 18.0f, top - 48.0f,
                                      size + 36.0f, size + 137.0f },
                         0.06f, 10, (Color){ 24, 37, 46, 250 });
    DrawCenteredText("CITY MAP", (int)top - 34, 24, RAYWHITE);
    DrawRectangle((int)left, (int)top, (int)size, (int)size,
                  (Color){ 99, 119, 89, 255 });
    const int cityEnd = world->generatorVersion >= 7 ?
                        WORLD_V7_CITY_END : CITY_END;
    const int roadCount = (cityEnd - CITY_START) / 32;
    for (int road = 0; road <= roadCount; road++) {
        const float at = (float)(CITY_START + road * 32) * scale;
        DrawRectangle((int)(left + at - scale * 2.0f), (int)top,
                      (int)(scale * 4.0f), (int)size, (Color){ 59, 65, 69, 255 });
        DrawRectangle((int)left, (int)(top + at - scale * 2.0f),
                      (int)size, (int)(scale * 4.0f), (Color){ 59, 65, 69, 255 });
    }
    for (int index = 0; index < world->parkCount; index++) {
        const WorldPark *park = &world->parks[index];
        DrawRectangle((int)(left + park->originX * scale),
                      (int)(top + park->originZ * scale),
                      (int)(park->size * scale), (int)(park->size * scale),
                      (Color){ 64, 128, 68, 255 });
    }
    for (int index = 0; index < world->buildingCount; index++) {
        const WorldBuilding *building = &world->buildings[index];
        if (!IsStore(building->kind)) continue;
        const int x = (int)(left + (building->originX + building->size / 2.0f) *
                            scale);
        const int y = (int)(top + (building->originZ + building->size / 2.0f) *
                            scale);
        const Color color = building->kind == BUILDING_SKETCHY_DEALER ?
                            (Color){ 255, 75, 50, 255 } : GOLD;
        DrawCircle(x, y, fmaxf(4.0f, scale * 2.0f), color);
        const char *label = building->kind == BUILDING_FOOD_SHOP ? "MARKET" :
            building->kind == BUILDING_VEHICLE_DEALERSHIP ? "MOTORS" :
            building->kind == BUILDING_WEAPON_SHOP ? "SUPPLY" :
            building->kind == BUILDING_GENERAL_STORE ? "GOODS" : "DEALER";
        DrawText(label, x + 5, y - 5, 10, WHITE);
    }
    const int playerX = (int)(left + player->position.x * scale);
    const int playerY = (int)(top + player->position.z * scale);
    DrawCircle(playerX, playerY, 6.0f, SKYBLUE);
    DrawCircleLines(playerX, playerY, 9.0f, WHITE);
    DrawText("YOU", playerX + 8, playerY - 7, 12, WHITE);
    DrawText("Gold: shops   Red: The Plug", (int)left, (int)(top + size + 12.0f),
             15, GOLD);
    DrawCenteredText("B or button: BlackChat*   C map   E close phone",
                     (int)(top + size + 38.0f), 14,
                     LIGHTGRAY);
    return Button((Rectangle){ left + size / 2.0f - 100.0f,
        top + size + 57.0f, 200.0f, 34.0f }, "Open BlackChat");
}

static bool DrawBlackChat(const World *world, const Player *player)
{
    const Rectangle panel = { (float)GetScreenWidth() / 2.0f - 280.0f,
                              (float)GetScreenHeight() / 2.0f - 190.0f,
                              560.0f, 380.0f };
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                  (Color){ 0, 0, 0, 180 });
    DrawRectangleRounded(panel, 0.06f, 10, (Color){ 24, 35, 44, 250 });
    DrawCenteredText("BLACKCHAT*", (int)panel.y + 24, 30, (Color){ 162, 108, 198, 255 });
    DrawCenteredText("Message The Plug", (int)panel.y + 66, 17,
                     LIGHTGRAY);
    if (world->dealerTextPending) {
        const double remaining = fmax(0.0, world->dealerArrivalMinutes -
                                           world->elapsedGameMinutes);
        DrawCenteredText(TextFormat("The Plug is on the way: %.0f game minutes",
                                    remaining), (int)panel.y + 135, 18, GOLD);
        DrawCenteredText(TextFormat("Meet at %.1f, %.1f",
                                    world->dealerMeetX, world->dealerMeetZ),
                         (int)panel.y + 166, 17, RAYWHITE);
    } else if (world->dealerArrived) {
        DrawCenteredText(TextFormat("The Plug arrived at %.1f, %.1f",
                                    world->dealerMeetX, world->dealerMeetZ),
                         (int)panel.y + 145, 18, GREEN);
        DrawCenteredText("Your last promised meeting is complete.",
                         (int)panel.y + 176, 16, LIGHTGRAY);
    } else {
        DrawCenteredText("No messages yet.", (int)panel.y + 150, 18, LIGHTGRAY);
    }
    DrawCenteredText(TextFormat("Messages sent: %d", world->dealerTextCount),
                     (int)panel.y + 215, 15, LIGHTGRAY);
    DrawCenteredText(TextFormat("Current location: %.1f, %.1f",
                                player->position.x, player->position.z),
                     (int)panel.y + 244, 15, LIGHTGRAY);
    const bool send = Button((Rectangle){ panel.x + 95.0f, panel.y + 284.0f,
        370.0f, 48.0f }, "Text The Plug to meet me here");
    DrawCenteredText("ENTER text   B back to map   E or ESC close phone",
                     (int)panel.y + 348, 14, LIGHTGRAY);
    return send;
}

static void TextDealer(World *world, const Player *player,
                       char *message, size_t messageCapacity)
{
    world->dealerMeetX = player->position.x;
    world->dealerMeetZ = player->position.z;
    world->dealerArrivalMinutes = world->elapsedGameMinutes + 60.0;
    world->dealerTextPending = true;
    world->dealerArrived = false;
    world->dealerTextCount++;
    snprintf(message, messageCapacity,
             "Message sent. The Plug will meet you here in 1 game hour.");
}

static void UpdateDealerDelivery(World *world, char *message,
                                 size_t messageCapacity)
{
    if (!world->dealerTextPending ||
        world->elapsedGameMinutes < world->dealerArrivalMinutes) return;
    world->dealerTextPending = false;
    world->dealerArrived = true;
    snprintf(message, messageCapacity,
             "The Plug has arrived at your promised location.");
}

static bool ParseAdminNumber(const char *text, float *value)
{
    char *end = NULL;
    errno = 0;
    const float parsed = strtof(text, &end);
    if (errno != 0 || end == text || *end != '\0' || !isfinite(parsed)) {
        return false;
    }
    *value = parsed;
    return true;
}

static bool ApplyAdminCommand(World *world, Player *player, const char *command,
                              char *message, size_t messageCapacity)
{
    char first[32] = "";
    char second[32] = "";
    char valueText[32] = "";
    char extra[32] = "";
    const int argumentCount = sscanf(command, "%31s %31s %31s %31s",
                                     first, second, valueText, extra);
    if (argumentCount == 2 && strcmp(first, "teleport") == 0 &&
        strcmp(second, "home") == 0) {
        ParkCurrentVehicle(player);
        player->position = (Vector3){ (float)world->homeX + 0.5f,
                                      (float)world->homeY,
                                      (float)world->homeZ + 0.5f };
        player->verticalVelocity = 0.0f;
        PlayerUpdateCamera(player);
        snprintf(message, messageCapacity, "Teleported home.");
        return true;
    }
    if (argumentCount != 3) {
        snprintf(message, messageCapacity,
                 "Use the commands shown above.");
        return false;
    }

    float amount;
    if (strcmp(first, "money") == 0 &&
        (strcmp(second, "give") == 0 || strcmp(second, "remove") == 0)) {
        char *end = NULL;
        errno = 0;
        const long parsed = strtol(valueText, &end, 10);
        if (errno != 0 || end == valueText || *end != '\0' ||
            parsed <= 0 || parsed > INT_MAX) {
            snprintf(message, messageCapacity, "Amount must be a positive whole number.");
            return false;
        }
        if (strcmp(second, "give") == 0) {
            world->money = world->money > INT_MAX - (int)parsed ?
                           INT_MAX : world->money + (int)parsed;
            snprintf(message, messageCapacity, "Added $%ld.", parsed);
        } else {
            world->money = world->money > parsed ?
                           world->money - (int)parsed : 0;
            snprintf(message, messageCapacity, "Removed up to $%ld.", parsed);
        }
        return true;
    }
    if (strcmp(first, "speed") == 0 &&
        (strcmp(second, "increase") == 0 ||
         strcmp(second, "increate") == 0 ||
         strcmp(second, "decrease") == 0 ||
         strcmp(second, "decreate") == 0)) {
        if (!ParseAdminNumber(valueText, &amount) || amount <= 0.0f) {
            snprintf(message, messageCapacity, "Speed amount must be positive.");
            return false;
        }
        player->speedMultiplier +=
            strcmp(second, "decrease") == 0 ||
            strcmp(second, "decreate") == 0 ?
                                   -amount : amount;
        if (player->speedMultiplier < 0.25f) player->speedMultiplier = 0.25f;
        if (player->speedMultiplier > 5.0f) player->speedMultiplier = 5.0f;
        snprintf(message, messageCapacity, "Movement speed multiplier: %.2fx",
                 player->speedMultiplier);
        return true;
    }
    if (strcmp(first, "time") == 0 && strcmp(second, "set") == 0) {
        if (!ParseAdminNumber(valueText, &amount) ||
            amount < 0.0f || amount >= 24.0f) {
            snprintf(message, messageCapacity, "Time must be an hour from 0 to <24.");
            return false;
        }
        world->timeOfDayMinutes = (double)amount * 60.0;
        snprintf(message, messageCapacity, "In-game time set to %02d:%02d.",
                 (int)amount, (int)((amount - floorf(amount)) * 60.0f));
        return true;
    }
    if (strcmp(first, "weather") == 0 && strcmp(second, "set") == 0) {
        if (strcmp(valueText, "rain") == 0) {
            world->weatherOverride = WEATHER_RAIN;
            snprintf(message, messageCapacity, "Weather set to rain.");
            return true;
        }
        if (strcmp(valueText, "sunny") == 0) {
            world->weatherOverride = WEATHER_CLEAR;
            snprintf(message, messageCapacity, "Weather set to sunny.");
            return true;
        }
        snprintf(message, messageCapacity, "Weather must be rain or sunny.");
        return false;
    }
    snprintf(message, messageCapacity, "Unknown admin command.");
    return false;
}

static void DrawAdminTerminal(bool authenticated, const char *input,
                              const char *message)
{
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                  (Color){ 0, 0, 0, 155 });
    const Rectangle panel = { (float)GetScreenWidth() / 2.0f - 380.0f,
                              (float)GetScreenHeight() / 2.0f - 225.0f,
                              760.0f, 450.0f };
    DrawRectangleRounded(panel, 0.05f, 8, (Color){ 10, 15, 20, 248 });
    DrawText("GEEKED CRIMINALS // ADMIN TERMINAL",
             (int)panel.x + 26, (int)panel.y + 22, 21, GREEN);
    if (!authenticated) {
        char maskedInput[128];
        const size_t inputLength = strlen(input);
        const size_t maskLength = inputLength < sizeof(maskedInput) - 1 ?
                                  inputLength : sizeof(maskedInput) - 1;
        memset(maskedInput, '*', maskLength);
        maskedInput[maskLength] = '\0';
        DrawText("Password required:", (int)panel.x + 26,
                 (int)panel.y + 102, 20, RAYWHITE);
        DrawText(TextFormat("> %s", maskedInput), (int)panel.x + 26,
                 (int)panel.y + 145, 22, GOLD);
        DrawText("ENTER submit   ESC close", (int)panel.x + 26,
                 (int)panel.y + 206, 16, LIGHTGRAY);
    } else {
        DrawText("money give/remove <amount>", (int)panel.x + 26,
                 (int)panel.y + 82, 16, RAYWHITE);
        DrawText("speed increase/decrease <amount>", (int)panel.x + 26,
                 (int)panel.y + 111, 16, RAYWHITE);
        DrawText("time set <hour 0-23.99>", (int)panel.x + 26,
                 (int)panel.y + 140, 16, RAYWHITE);
        DrawText("weather set rain/sunny", (int)panel.x + 26,
                 (int)panel.y + 169, 16, RAYWHITE);
        DrawText("teleport home", (int)panel.x + 26,
                 (int)panel.y + 198, 16, RAYWHITE);
        DrawText(TextFormat("> %s", input), (int)panel.x + 26,
                 (int)panel.y + 250, 20, GOLD);
        DrawText(message, (int)panel.x + 26, (int)panel.y + 302, 16,
                 message[0] == '\0' ? LIGHTGRAY : GREEN);
        DrawText("ENTER execute   BACKSPACE edit   ESC close",
                 (int)panel.x + 26, (int)panel.y + 365, 16, LIGHTGRAY);
    }
    if (message[0] != '\0' && !authenticated) {
        DrawText(message, (int)panel.x + 26, (int)panel.y + 270, 16, RED);
    }
}

static void AddVapeCloud(VapeCloud *clouds, int *nextCloud,
                         const Player *player, WorldItemType tier)
{
    if (!IsVape(tier)) return;
    VapeCloud *cloud = &clouds[*nextCloud];
    cloud->position = player->camera.position;
    cloud->position.x += (player->camera.target.x - player->camera.position.x) * 1.1f;
    cloud->position.y += (player->camera.target.y - player->camera.position.y) * 1.1f;
    cloud->position.z += (player->camera.target.z - player->camera.position.z) * 1.1f;
    cloud->age = 0.001f;
    cloud->tier = tier;
    *nextCloud = (*nextCloud + 1) % 8;
}

static void DrawVapeClouds(const VapeCloud *clouds)
{
    static const Color colors[] = {
        { 195, 205, 215, 72 }, { 130, 205, 220, 82 },
        { 190, 130, 220, 90 }
    };
    for (int index = 0; index < 8; index++) {
        const VapeCloud *cloud = &clouds[index];
        if (cloud->age <= 0.0f || cloud->age >= 4.0f) continue;
        const int colorIndex = (int)cloud->tier - (int)ITEM_VAPE_MILD;
        if (colorIndex < 0 || colorIndex >= (int)(sizeof(colors) / sizeof(colors[0]))) {
            continue;
        }
        const float expansion = 0.35f + cloud->age * 0.25f;
        const Color color = colors[colorIndex];
        const float fade = 1.0f - cloud->age / 4.0f;
        Color puffColor = color;
        puffColor.a = (unsigned char)((float)color.a * fade);
        const float puffWidth = 0.28f + cloud->age * 0.12f;
        const float puffHeight = 0.2f + cloud->age * 0.08f;
        const float rise = cloud->position.y + cloud->age * 0.55f;
        DrawCube((Vector3){ cloud->position.x, rise, cloud->position.z },
                 puffWidth * 2.0f, puffHeight, puffWidth * 1.5f, puffColor);
        DrawCube((Vector3){ cloud->position.x - expansion * 0.7f,
                            rise + puffHeight * 0.6f,
                            cloud->position.z + expansion * 0.25f },
                 puffWidth, puffHeight * 0.7f, puffWidth, puffColor);
    }
}

static float HallucinationIntensity(const World *world)
{
    if (world == NULL || world->hallucinationTier <= 0 ||
        world->hallucinationUntilMinutes <= world->elapsedGameMinutes) {
        return 0.0f;
    }
    if (world->hallucinationTier != 1) return 1.0f;

    const double remaining = world->hallucinationUntilMinutes -
                             world->elapsedGameMinutes;
    if (remaining >= 15.0) return 1.0f;
    const float fade = (float)(remaining / 15.0);
    return fade * fade * (3.0f - 2.0f * fade);
}

static void DrawHallucinatedPerson(const World *world,
                                   const WorldPedestrian *pedestrian,
                                   int index, float phase, float intensity)
{
    if (pedestrian->downTimer > 0.0f) return;
    const float ground = (float)WorldGetSurfaceHeight(
        world, (int)pedestrian->x, (int)pedestrian->z) + 1.0f;
    const float offset = phase + (float)index * 1.7f;
    const float x = pedestrian->x + 0.28f * sinf(offset);
    const float z = pedestrian->z + 0.28f * cosf(offset);
    static const Color shirts[] = {
        { 214, 54, 126, 255 }, { 67, 204, 207, 255 },
        { 235, 169, 54, 255 }, { 121, 82, 226, 255 }
    };
    Color shirt = shirts[index % 4];
    shirt.a = (unsigned char)(245.0f * intensity);
    const float stride = sinf((float)GetTime() * pedestrian->speed * 7.0f +
                              pedestrian->progress) * 0.16f;
    const float echoX = x + sinf(offset * 1.7f) * 0.46f;
    const float echoZ = z + cosf(offset * 1.3f) * 0.46f;
    const Color echo = (Color){ 235, 104, 221,
                                (unsigned char)(105.0f * intensity) };
    DrawCube((Vector3){ echoX, ground + 1.0f, echoZ },
             0.55f, 0.9f, 0.44f, echo);
    DrawCube((Vector3){ x, ground + 1.0f, z },
             0.45f, 0.72f, 0.34f, shirt);
    DrawSphere((Vector3){ x, ground + 1.58f, z }, 0.22f,
               (Color){ 218, 210, 230, (unsigned char)(230.0f * intensity) });
    for (int side = -1; side <= 1; side += 2) {
        DrawCube((Vector3){ x + (float)side * 0.15f,
                            ground + 0.4f + stride, z },
                 0.15f, 0.55f, 0.17f, echo);
        DrawCube((Vector3){ x + (float)side * 0.3f,
                            ground + 1.0f, z },
                 0.14f, 0.58f, 0.16f, shirt);
    }
}

static void DrawHallucinations(const World *world, const Player *player)
{
    const float intensity = HallucinationIntensity(world);
    if (intensity <= 0.0f) return;
    const float phase = (float)GetTime();
    if (world->hallucinationTier == 1) {
        static const Color colors[] = {
            { 255, 74, 141, 255 }, { 81, 238, 230, 255 },
            { 255, 208, 68, 255 }, { 149, 95, 255, 255 }
        };
        for (int index = 0; index < 16; index++) {
            const float angle = phase * (0.42f + (float)(index % 3) * 0.11f) +
                                (float)index * 0.393f;
            const float radius = 2.0f + (float)(index % 5) * 0.8f;
            const Vector3 circle = {
                player->position.x + sinf(angle) * radius,
                player->position.y + 1.0f +
                    sinf(angle * 1.6f + (float)index) * 1.15f,
                player->position.z + cosf(angle) * radius
            };
            Color color = colors[index % 4];
            color.a = (unsigned char)(245.0f * intensity);
            const float size = (0.27f + (float)(index % 4) * 0.1f) *
                               (0.9f + 0.15f * sinf(phase * 2.0f + index));
            DrawSphere(circle, size, color);
            DrawSphereWires(circle, size * 1.45f, 8, 8, color);
        }
        return;
    }

    const int pedestrianCount = WorldGetPedestrianCount(world);
    if (pedestrianCount <= 0) return;
    for (int index = 0; index < 12; index++) {
        const WorldPedestrian *pedestrian =
            &world->pedestrians[(index * 5 + 2) % pedestrianCount];
        const float dx = player->position.x - pedestrian->x;
        const float dz = player->position.z - pedestrian->z;
        if (dx * dx + dz * dz > 85.0f * 85.0f) continue;
        DrawHallucinatedPerson(world, pedestrian, index, phase, intensity);
    }
}

static void DrawHallucinationColorOverlay(const World *world)
{
    const float intensity = HallucinationIntensity(world);
    if (intensity <= 0.0f) return;
    const float time = (float)GetTime();
    const float phase = time * 0.68f;
    const float strength = world->hallucinationTier == 1 ? 44.0f : 88.0f;
    const float baseAlpha = world->hallucinationTier == 1 ? 36.0f : 72.0f;
    const unsigned char alpha = (unsigned char)(
        (baseAlpha + strength * (0.5f + 0.5f * sinf(phase))) * intensity);
    const Color tint = {
        (unsigned char)(128.0f + 127.0f * sinf(phase * 0.53f)),
        (unsigned char)(128.0f + 127.0f * sinf(phase * 0.53f + 2.1f)),
        (unsigned char)(128.0f + 127.0f * sinf(phase * 0.53f + 4.2f)),
        alpha
    };
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), tint);
}

static void DrawHallucinationStatus(const World *world)
{
    const float intensity = HallucinationIntensity(world);
    if (intensity <= 0.0f) return;

    static const Color rainbow[] = {
        { 255, 91, 91, 255 }, { 255, 180, 71, 255 },
        { 252, 235, 92, 255 }, { 110, 224, 120, 255 },
        { 87, 190, 255, 255 }, { 190, 119, 255, 255 }
    };
    const float time = (float)GetTime();
    const int circleCount = world->hallucinationTier == 1 ? 16 : 28;
    const int dotCount = world->hallucinationTier == 1 ? 48 : 96;
    const float width = (float)GetScreenWidth();
    const float height = (float)GetScreenHeight();
    const unsigned int seed = (unsigned int)world->seed;
    for (int index = 0; index < circleCount; index++) {
        const unsigned int hash = CloudHash(seed +
            (unsigned int)index * 0x9e3779b9u);
        const float baseX = (float)(hash % 10000u) / 10000.0f * width;
        const float baseY = (float)((hash >> 12) % 10000u) / 10000.0f * height;
        const float x = fmodf(baseX + sinf(time * 0.42f + index) * 38.0f + width,
                              width);
        const float y = fmodf(baseY + cosf(time * 0.31f + index * 1.7f) * 34.0f +
                              height, height);
        Color color = rainbow[(index + (int)(time * 0.8f)) %
                              (int)(sizeof(rainbow) / sizeof(rainbow[0]))];
        color.a = (unsigned char)((world->hallucinationTier == 1 ? 205.0f :
                                   240.0f) * intensity);
        const float radius = 14.0f + (float)(hash % 34u) +
                             sinf(time * 1.2f + index) * 5.0f;
        DrawCircleLines((int)x, (int)y, (int)radius, color);
        DrawCircle((int)x, (int)y, world->hallucinationTier == 1 ? 4.0f : 5.0f,
                   color);
    }
    for (int index = 0; index < dotCount; index++) {
        const unsigned int hash = CloudHash(seed ^
            ((unsigned int)index + 1u) * 0x85ebca6bu);
        const float baseX = (float)(hash % 10000u) / 10000.0f * width;
        const float baseY = (float)((hash >> 11) % 10000u) / 10000.0f * height;
        const float x = fmodf(baseX + sinf(time * 0.7f + index * 2.1f) * 28.0f +
                              width, width);
        const float y = fmodf(baseY + cosf(time * 0.53f + index * 1.3f) * 24.0f +
                              height, height);
        Color color = rainbow[(index * 5 + (int)(time * 1.2f)) %
                              (int)(sizeof(rainbow) / sizeof(rainbow[0]))];
        color.a = (unsigned char)((world->hallucinationTier == 1 ? 200.0f :
                                   235.0f) * intensity);
        const float radius = world->hallucinationTier == 1 ? 3.5f : 5.0f;
        DrawCircle((int)x, (int)y, radius, color);
    }

    const double remaining = world->hallucinationUntilMinutes -
                             world->elapsedGameMinutes;
    const int hours = (int)(remaining / 60.0);
    const int minutes = (int)(remaining - hours * 60.0);
    const char *status = world->hallucinationTier == 1 ?
        TextFormat("GEEKED  %dh %02dm", hours, minutes) :
        TextFormat("FRIED  %dh %02dm", hours, minutes);
    DrawRectangleRounded((Rectangle){ 14.0f, height - 38.0f,
                                      (float)MeasureText(status, 15) + 22.0f,
                                      28.0f }, 0.18f, 6,
                         (Color){ 13, 19, 26,
                                  (unsigned char)(190.0f * intensity) });
    Color statusColor = RAYWHITE;
    statusColor.a = (unsigned char)(255.0f * intensity);
    DrawText(status, 24, (int)height - 31, 15, statusColor);
}

static void DrawVapeHud(WorldItemType equippedVape, float inhaleTime,
                        float coughTimer)
{
    if (equippedVape != ITEM_NONE && inhaleTime > 0.0f) {
        const int seconds = (int)floorf(inhaleTime);
        const char *counter = TextFormat("YART  %d/10 sec", seconds);
        const int width = MeasureText(counter, 18);
        DrawRectangleRounded((Rectangle){
            (float)GetScreenWidth() / 2.0f - (float)width / 2.0f - 15.0f,
            (float)GetScreenHeight() - 115.0f, (float)width + 30.0f, 38.0f
        }, 0.18f, 8, (Color){ 17, 26, 34, 215 });
        DrawText(counter, (GetScreenWidth() - width) / 2,
                 GetScreenHeight() - 105, 18, (Color){ 173, 224, 240, 255 });
    }
    if (coughTimer > 0.0f) {
        DrawCenteredText("COUGHING", GetScreenHeight() / 2 + 72, 22,
                         (Color){ 236, 201, 140, 255 });
    }
}

static void DrawMeleeSwing(float timer, WorldItemType weapon)
{
    if (timer <= 0.0f) return;
    const float progress = 1.0f - timer / 0.38f;
    const float swing = sinf(progress * PI);
    const float screenWidth = (float)GetScreenWidth();
    const float screenHeight = (float)GetScreenHeight();
    const float handX = screenWidth * 0.79f - swing * screenWidth * 0.12f;
    const float handY = screenHeight * 0.83f - swing * screenHeight * 0.14f;
    const float rotation = -18.0f + swing * 78.0f;
    const Color sleeve = (Color){ 47, 66, 83, 255 };
    const Color skin = (Color){ 199, 151, 117, 255 };

    DrawRectanglePro((Rectangle){ handX + 30.0f, handY + 36.0f, 92.0f, 48.0f },
                     (Vector2){ 46.0f, 24.0f }, rotation, sleeve);
    if (weapon == ITEM_BAT || weapon == ITEM_PIPE_WRENCH ||
        weapon == ITEM_POCKET_KNIFE) {
        const Color tool = weapon == ITEM_BAT ?
            (Color){ 134, 91, 56, 255 } :
            weapon == ITEM_PIPE_WRENCH ?
            (Color){ 151, 161, 168, 255 } :
            (Color){ 193, 205, 211, 255 };
        DrawRectanglePro((Rectangle){ handX - 18.0f, handY + 5.0f,
                                      weapon == ITEM_POCKET_KNIFE ? 66.0f : 104.0f,
                                      weapon == ITEM_POCKET_KNIFE ? 8.0f : 12.0f },
                         (Vector2){ 12.0f, 6.0f }, rotation - 32.0f, tool);
    }
    DrawRectanglePro((Rectangle){ handX - 4.0f, handY - 5.0f, 38.0f, 34.0f },
                     (Vector2){ 19.0f, 17.0f }, rotation, skin);
}

static void DrawTutorialOverlay(int step)
{
    static const char *title[] = {
        "Welcome to your new world",
        "Explore the village",
        "Your first quest"
    };
    static const char *body[] = {
        "W/A/S/D move, SPACE jumps, CTRL crouches, mouse looks; E interacts.",
        "Find shops, parks, crosswalks, and unique city buildings.",
        "Use shop menus, store items in your inventory, and earn quest money."
    };
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), (Color){ 0, 0, 0, 90 });
    const Rectangle panel = { (float)GetScreenWidth() / 2.0f - 290.0f,
                              (float)GetScreenHeight() / 2.0f - 105.0f,
                              580.0f, 210.0f };
    DrawRectangleRounded(panel, 0.08f, 10, (Color){ 28, 42, 52, 245 });
    DrawCenteredText(title[step], (int)panel.y + 32, 28, RAYWHITE);
    DrawCenteredText(body[step], (int)panel.y + 95, 18, LIGHTGRAY);
    DrawCenteredText("Press ENTER to continue   ESC to return to the menu",
                     (int)panel.y + 157, 16, GOLD);
}

static void SaveWorldFiles(World *world, const Player *player, bool *worldSaved)
{
    if (player->worldPositionActive) {
        world->playerPositionValid = true;
        world->playerX = player->position.x;
        world->playerY = player->position.y;
        world->playerZ = player->position.z;
        world->playerYaw = player->yaw;
    }
    char worldPath[128];
    snprintf(worldPath, sizeof(worldPath), "worlds/world-%d.vxl", world->seed);

    const bool savedWorldFile = WorldSave(world, worldPath);
    if (!savedWorldFile) {
        TraceLog(LOG_ERROR, "Could not save world %d to %s", world->seed, worldPath);
    }

    *worldSaved = WorldSave(world, AUTOSAVE_PATH);
    if (*worldSaved) {
        TraceLog(LOG_INFO, "Updated world autosave with seed %d", world->seed);
    } else {
        TraceLog(LOG_ERROR, "Could not update world autosave at %s", AUTOSAVE_PATH);
    }
}

static bool KeyIsUsed(Settings *settings, int key, BindingAction except)
{
    for (int action = 0; action < BINDING_COUNT; action++) {
        if (action == except) continue;
        const int *boundKey = GetBinding(settings, (BindingAction)action);
        if (boundKey != NULL && *boundKey == key) return true;
    }
    return false;
}

static void DrawStats(const World *world, const Player *player)
{
    DrawRectangle(12, 12, 264, 118, (Color){ 12, 18, 24, 205 });
    DrawText(TextFormat("FPS: %d", GetFPS()), 24, 22, 18, RAYWHITE);
    DrawText(TextFormat("Position: %.1f, %.1f, %.1f", player->position.x,
                        player->position.y, player->position.z),
             24, 48, 16, RAYWHITE);
    DrawText(TextFormat("Chunks: %d  Seed: %d",
                        WorldGetChunkCount(world), world->seed),
             24, 72, 16, RAYWHITE);
    DrawText("ESC menu  WASD move  SPACE jump  CTRL crouch  E shop/inventory  C map  F hit  G quests  H food",
             24, 98, 14, LIGHTGRAY);
    if (IsGamepadAvailable(0)) {
        DrawText("Controller: L stick move  R stick look  A jump  X use  B hit  Y map  START menu",
                 24, 119, 14, LIGHTGRAY);
    }
}

static void DrawMenu(Settings *settings, GameScreen *screen, bool worldSaved,
                     bool *continueWorld, bool *generateWorld, bool *quitRequested)
{
    const float centerX = (float)GetScreenWidth() / 2.0f;
    const int titleY = 108 + (int)(sinf((float)GetTime() * 1.5f) * 4.0f);
    DrawCenteredText("GEEKED CRIMINALS", titleY, 54, RAYWHITE);

    float buttonY = 260.0f;
    if (worldSaved) {
        if (Button((Rectangle){ centerX - 145.0f, buttonY, 290.0f, 52.0f },
                   "Continue World")) {
            *continueWorld = true;
        }
        buttonY += 64.0f;
    }

    const Rectangle button = { centerX - 145.0f, buttonY, 290.0f, 52.0f };
    if (Button(button, "Generate World")) *generateWorld = true;
    if (Button((Rectangle){ centerX - 145.0f, buttonY + 62.0f, 290.0f, 52.0f },
               "Load World")) {
        *screen = SCREEN_WORLDS;
    }
    if (Button((Rectangle){ centerX - 145.0f, buttonY + 124.0f, 290.0f, 52.0f },
               "Settings")) {
        *screen = SCREEN_SETTINGS;
    }
    if (Button((Rectangle){ centerX - 145.0f, buttonY + 186.0f, 290.0f, 52.0f },
               "Quit Game")) {
        *quitRequested = true;
    }

    DrawCenteredText(TextFormat("Movement: %s %s %s %s    Jump: %s    Crouch: %s",
                                GetKeyLabel(settings->forwardKey),
                                GetKeyLabel(settings->leftKey),
                                GetKeyLabel(settings->backwardKey),
                                GetKeyLabel(settings->rightKey),
                                GetKeyLabel(settings->jumpKey),
                                GetKeyLabel(settings->crouchKey)),
                    642, 17, LIGHTGRAY);
    if (IsGamepadAvailable(0)) {
        DrawCenteredText("Controller: left stick + A to navigate/select",
                         674, 14, LIGHTGRAY);
    }
}

static void DrawWorldSelection(const int *seeds, int count, int *scrollOffset,
                               int *selectedSeed, bool *loadRequested,
                               int *pendingDeleteSeed, bool *deleteConfirmation,
                               bool *deleteRequested, GameScreen *screen)
{
    const bool confirmationWasOpen = *deleteConfirmation;
    const float centerX = (float)GetScreenWidth() / 2.0f;
    DrawCenteredText("SAVED WORLDS", 72, 42, RAYWHITE);

    if (count == 0) {
        DrawCenteredText("No saved worlds yet. Generate one from the main menu.",
                         230, 18, LIGHTGRAY);
    }

    const int end = (*scrollOffset + VISIBLE_WORLDS < count) ?
                    *scrollOffset + VISIBLE_WORLDS : count;
    for (int index = *scrollOffset; index < end; index++) {
        const float y = 145.0f + (float)(index - *scrollOffset) * 54.0f;
        if (Button((Rectangle){ centerX - 235.0f, y, 330.0f, 46.0f },
                   TextFormat("World seed %d", seeds[index]))) {
            *selectedSeed = seeds[index];
            *loadRequested = true;
        }
        if (Button((Rectangle){ centerX + 105.0f, y, 130.0f, 46.0f },
                   "Delete")) {
            *pendingDeleteSeed = seeds[index];
            *deleteConfirmation = true;
        }
    }

    if (Button((Rectangle){ centerX - 220.0f, 540.0f, 130.0f, 44.0f },
               "Previous")) {
        if (*scrollOffset >= VISIBLE_WORLDS) *scrollOffset -= VISIBLE_WORLDS;
        else *scrollOffset = 0;
    }
    if (Button((Rectangle){ centerX - 65.0f, 540.0f, 130.0f, 44.0f },
               TextFormat("%d-%d / %d", count == 0 ? 0 : *scrollOffset + 1,
                          end, count))) {
        *scrollOffset = 0;
    }
    if (Button((Rectangle){ centerX + 90.0f, 540.0f, 130.0f, 44.0f },
               "Next")) {
        if (*scrollOffset + VISIBLE_WORLDS < count) *scrollOffset += VISIBLE_WORLDS;
    }
    if (Button((Rectangle){ centerX - 100.0f, 610.0f, 200.0f, 46.0f },
               "Back to Menu")) {
        *screen = SCREEN_MENU;
        *deleteConfirmation = false;
    }

    if (*deleteConfirmation) {
        DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                      (Color){ 0, 0, 0, 140 });
        const Rectangle panel = { centerX - 250.0f, 290.0f, 500.0f, 150.0f };
        DrawRectangleRounded(panel, 0.08f, 10, (Color){ 28, 42, 52, 250 });
        DrawCenteredText(TextFormat("Delete world seed %d?", *pendingDeleteSeed),
                         315, 22, RAYWHITE);
        if (confirmationWasOpen &&
            Button((Rectangle){ centerX - 215.0f, 365.0f, 190.0f, 48.0f },
                   "Delete World")) {
            *deleteRequested = true;
        }
        if (confirmationWasOpen &&
            Button((Rectangle){ centerX + 25.0f, 365.0f, 190.0f, 48.0f },
                   "Cancel")) {
            *deleteConfirmation = false;
        }
    }
}

static void DrawSettings(Settings *settings, GameScreen *screen,
                         BindingAction *waitingForKey, char *message)
{
    const float centerX = (float)GetScreenWidth() / 2.0f;
    DrawCenteredText("SETTINGS", 72, 42, RAYWHITE);
    DrawCenteredText("Select a control, then press the key you want to use.",
                     130, 18, LIGHTGRAY);

    for (int action = 0; action < BINDING_COUNT; action++) {
        const float y = 160.0f + (float)action * 52.0f;
        const Rectangle row = { centerX - 250.0f, y, 500.0f, 44.0f };
        const int *key = GetBinding(settings, (BindingAction)action);
        const char *value = (*waitingForKey == action) ? "Press a key..." :
                            GetKeyLabel(*key);
        const bool hovered = CheckCollisionPointRec(GetMousePosition(), row);
        DrawRectangleRounded(row, 0.14f, 8,
                             hovered ? (Color){ 55, 79, 91, 255 } :
                                       (Color){ 35, 48, 58, 255 });
        DrawText(bindingNames[action], (int)row.x + 18, (int)row.y + 12,
                 18, RAYWHITE);
        const int valueWidth = MeasureText(value, 18);
        DrawText(value, (int)(row.x + row.width - 22.0f - (float)valueWidth),
                 (int)row.y + 12, 18,
                 (*waitingForKey == action) ? GOLD : LIGHTGRAY);
        if (hovered && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            *waitingForKey = (BindingAction)action;
            message[0] = '\0';
        }
    }

    const char *overlayText = settings->showStats ? "Stats overlay: ON" :
                                                   "Stats overlay: OFF";
    if (Button((Rectangle){ centerX - 250.0f, 500.0f, 240.0f, 46.0f },
               overlayText)) {
        settings->showStats = !settings->showStats;
        SettingsSave(settings, SETTINGS_PATH);
        TraceLog(LOG_INFO, "Statistics overlay %s",
                 settings->showStats ? "enabled" : "disabled");
    }
    if (Button((Rectangle){ centerX + 10.0f, 500.0f, 240.0f, 46.0f },
               TextFormat("Graphics: %s", GetGraphicsQualityName(settings->graphicsQuality)))) {
        settings->graphicsQuality = (settings->graphicsQuality + 1) % 3;
        SettingsSave(settings, SETTINGS_PATH);
        TraceLog(LOG_INFO, "Graphics quality set to %s",
                 GetGraphicsQualityName(settings->graphicsQuality));
    }
    if (Button((Rectangle){ centerX - 100.0f, 560.0f, 200.0f, 44.0f },
               "Back to Menu")) {
        *screen = SCREEN_MENU;
        *waitingForKey = BINDING_NONE;
        SettingsSave(settings, SETTINGS_PATH);
    }

    DrawCenteredText(message, 620, 17, message[0] ? GOLD : LIGHTGRAY);
    DrawCenteredText("Saved automatically. High-quality MSAA applies after restart.",
                     655, 14, GRAY);
}

int main(void)
{
    Settings settings;
    SettingsDefaults(&settings);
    SettingsLoad(&settings, SETTINGS_PATH);

    SetConfigFlags(FLAG_VSYNC_HINT |
                   (settings.graphicsQuality >= 2 ? FLAG_MSAA_4X_HINT : 0));
    SetTraceLogLevel(LOG_INFO);
    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "Geeked Criminals");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    TraceLog(LOG_INFO, "Geeked Criminals started (raylib %s)", RAYLIB_VERSION);
    GameAudio audio;
    if (!GameAudioInit(&audio)) {
        TraceLog(LOG_WARNING, "Audio device or procedural sounds unavailable.");
    }
    DiscordPresence discordPresence;
    DiscordPresenceInit(&discordPresence);

    if (mkdir("worlds", 0755) != 0 && errno != EEXIST) {
        TraceLog(LOG_WARNING, "Could not create worlds directory: %s", strerror(errno));
    }

    static World world;
    Player player = { 0 };
    WorldRenderer renderer = { 0 };
    bool worldReady = WorldLoad(&world, AUTOSAVE_PATH);
    bool worldSaved = worldReady;
    GameScreen screen = SCREEN_MENU;
    BindingAction waitingForKey = BINDING_NONE;
    char settingsMessage[128] = "";
    if (worldReady) {
        if (WorldRendererBuild(&renderer, &world, settings.graphicsQuality)) {
            TraceLog(LOG_INFO, "Loaded autosaved world with seed %d", world.seed);
        } else {
            TraceLog(LOG_ERROR, "Could not build meshes for autosaved world");
            worldReady = false;
            worldSaved = false;
        }
    } else if (FileExists(AUTOSAVE_PATH)) {
        TraceLog(LOG_WARNING, "Could not load autosaved world at %s", AUTOSAVE_PATH);
    }

    int savedWorldSeeds[MAX_SAVED_WORLDS];
    int savedWorldCount = WorldListSavedSeeds("worlds", savedWorldSeeds,
                                              MAX_SAVED_WORLDS);
    int worldListOffset = 0;
    int selectedSeed = 0;
    int pendingDeleteSeed = 0;
    bool deleteConfirmation = false;
    bool deleteWorldRequested = false;
    bool loadWorldRequested = false;
    bool continueWorld = false;
    bool generateWorld = false;
    bool quitRequested = false;
    bool tutorialActive = false;
    bool questHintActive = false;
    bool questMenuOpen = false;
    bool inventoryOpen = false;
    bool phoneMapOpen = false;
    bool phoneBlackChatOpen = false;
    bool adminTerminalOpen = false;
    bool adminAuthenticated = false;
    char adminInput[128] = "";
    char adminMessage[128] = "";
    bool shopMenuOpen = false;
    int shopMenuBuilding = -1;
    int shopSelection = 0;
    int inventorySelection = 0;
    WorldItemType equippedVape = ITEM_NONE;
    int tutorialStep = 0;
    char gameMessage[192] = "";
    double gameMessageUntil = 0.0;
    float carDamageCooldown = 0.0f;
    float footstepTimer = 0.0f;
    float passingCarSoundTimer = 0.0f;
    float vapeInhaleTime = 0.0f;
    float vapeCoughTimer = 0.0f;
    float vapeHitTimer = 0.0f;
    float meleeSwingTimer = 0.0f;
    float stuckTimer = 0.0f;
    WorldItemType meleeSwingWeapon = ITEM_NONE;
    float deathScreenTimer = 0.0f;
    int vapeHitCounter = 0;
    double vapeHitTimes[32] = { 0.0 };
    int vapeHitCursor = 0;
    int vapeHitCount = 0;
    bool vapeBlockedUntilRelease = false;
    VapeCloud vapeClouds[8] = { 0 };
    int nextVapeCloud = 0;
    int seed = 0;
    double lastAutosaveTime = GetTime();

    while (!WindowShouldClose()) {
        const float deltaTime = GetFrameTime();
        const int qualityAtFrameStart = settings.graphicsQuality;
        const bool controllerUiActive = screen != SCREEN_GAME ||
            tutorialActive || questMenuOpen || inventoryOpen || phoneMapOpen ||
            phoneBlackChatOpen || adminTerminalOpen || shopMenuOpen;
        UpdateControllerCursor(deltaTime, controllerUiActive);
        const char *presenceDetails = screen == SCREEN_GAME ?
            "Exploring Geeked Criminals" :
            screen == SCREEN_SETTINGS ? "Changing game settings" :
            screen == SCREEN_WORLDS ? "Choosing a saved world" :
                                      "In the main menu";
        const char *presenceState = screen == SCREEN_GAME ?
            TextFormat("World seed %d", world.seed) :
            worldReady ? "A city is ready to play" :
                         "Ready to start a new city";
        DiscordPresenceUpdate(&discordPresence, presenceDetails, presenceState);
        if (screen == SCREEN_WORLDS) {
            const float wheel = GetMouseWheelMove();
            if (wheel != 0.0f) {
                worldListOffset -= (int)wheel;
                if (worldListOffset < 0) worldListOffset = 0;
                const int maxOffset = savedWorldCount > VISIBLE_WORLDS ?
                                      savedWorldCount - VISIBLE_WORLDS : 0;
                if (worldListOffset > maxOffset) worldListOffset = maxOffset;
            }
        }

        if (screen == SCREEN_GAME) {
            meleeSwingTimer = fmaxf(0.0f, meleeSwingTimer - deltaTime);
            if (IsKeyPressed(KEY_F2)) {
                adminTerminalOpen = !adminTerminalOpen;
                adminAuthenticated = false;
                adminInput[0] = '\0';
                adminMessage[0] = '\0';
                if (adminTerminalOpen) EnableCursor();
                else DisableCursor();
            } else if (adminTerminalOpen) {
                if (ActionPressed(KEY_ESCAPE,
                                  GAMEPAD_BUTTON_MIDDLE_RIGHT) ||
                    IsKeyPressed(KEY_F2)) {
                    adminTerminalOpen = false;
                    adminAuthenticated = false;
                    adminInput[0] = '\0';
                    DisableCursor();
                } else if (IsKeyPressed(KEY_BACKSPACE)) {
                    const size_t length = strlen(adminInput);
                    if (length > 0) adminInput[length - 1] = '\0';
                } else if (IsKeyPressed(KEY_ENTER)) {
                    if (!adminAuthenticated) {
                        if (strcmp(adminInput, ADMIN_PASSWORD) == 0) {
                            adminAuthenticated = true;
                            snprintf(adminMessage, sizeof(adminMessage),
                                     "Authenticated. Enter a command.");
                        } else {
                            snprintf(adminMessage, sizeof(adminMessage),
                                     "Incorrect password.");
                        }
                    } else if (adminInput[0] != '\0') {
                        ApplyAdminCommand(&world, &player, adminInput,
                                          adminMessage, sizeof(adminMessage));
                    }
                    adminInput[0] = '\0';
                } else {
                    int character = GetCharPressed();
                    while (character > 0) {
                        const size_t length = strlen(adminInput);
                        if (character >= 32 && character <= 126 &&
                            length + 1 < sizeof(adminInput)) {
                            adminInput[length] = (char)character;
                            adminInput[length + 1] = '\0';
                        }
                        character = GetCharPressed();
                    }
                }
            } else if (ActionPressed(KEY_ESCAPE, GAMEPAD_BUTTON_MIDDLE_RIGHT)) {
                if (shopMenuOpen || inventoryOpen || phoneMapOpen ||
                    phoneBlackChatOpen || questMenuOpen) {
                    shopMenuOpen = false;
                    inventoryOpen = false;
                    phoneMapOpen = false;
                    phoneBlackChatOpen = false;
                    questMenuOpen = false;
                    DisableCursor();
                } else {
                    if (worldReady) SaveWorldFiles(&world, &player, &worldSaved);
                    lastAutosaveTime = GetTime();
                    screen = SCREEN_MENU;
                    EnableCursor();
                }
                questMenuOpen = false;
            } else if (deathScreenTimer > 0.0f) {
                deathScreenTimer = fmaxf(0.0f, deathScreenTimer - deltaTime);
            } else if (tutorialActive) {
                if (ActionPressed(KEY_ENTER, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)) {
                    tutorialStep++;
                    if (tutorialStep >= 3) {
                        tutorialActive = false;
                        questHintActive = true;
                    }
                }
            } else if (shopMenuOpen) {
                ShopItem items[12];
                const WorldBuilding dealerShop = {
                    .kind = BUILDING_SKETCHY_DEALER
                };
                const WorldBuilding *shop = shopMenuBuilding == -2 ?
                    &dealerShop :
                    shopMenuBuilding >= 0 &&
                    shopMenuBuilding < world.buildingCount ?
                    &world.buildings[shopMenuBuilding] : NULL;
                const int itemCount = shop != NULL ?
                    GetShopItems(shop->kind, items) : 0;
                if (ActionPressed(KEY_E, GAMEPAD_BUTTON_RIGHT_FACE_LEFT)) {
                    shopMenuOpen = false;
                } else if ((IsKeyPressed(KEY_UP) ||
                            GamepadButtonPressed(GAMEPAD_BUTTON_LEFT_FACE_UP)) &&
                           itemCount > 0) {
                    shopSelection = (shopSelection + itemCount - 1) % itemCount;
                } else if ((IsKeyPressed(KEY_DOWN) ||
                            GamepadButtonPressed(GAMEPAD_BUTTON_LEFT_FACE_DOWN)) &&
                           itemCount > 0) {
                    shopSelection = (shopSelection + 1) % itemCount;
                } else if (ActionPressed(KEY_ENTER,
                                         GAMEPAD_BUTTON_RIGHT_FACE_DOWN) &&
                           itemCount > 0) {
                    const bool purchased = BuyShopItem(&world, &player,
                        shop, shopSelection,
                        gameMessage, sizeof(gameMessage));
                    if (purchased) GameAudioPlay(&audio, GAME_SOUND_BUY, 0.55f, 1.0f);
                    gameMessageUntil = GetTime() + 4.0;
                    if (purchased) shopMenuOpen = false;
                }
            } else if (inventoryOpen) {
                if (ActionPressed(KEY_E, GAMEPAD_BUTTON_RIGHT_FACE_LEFT)) {
                    inventoryOpen = false;
                    DisableCursor();
                } else if (ActionPressed(KEY_C,
                                         GAMEPAD_BUTTON_RIGHT_FACE_UP)) {
                    inventoryOpen = false;
                    phoneMapOpen = true;
                } else if (IsKeyPressed(KEY_UP) ||
                           GamepadButtonPressed(GAMEPAD_BUTTON_LEFT_FACE_UP)) {
                    inventorySelection = inventorySelection >= 2 ?
                        inventorySelection - 2 : inventorySelection + 8;
                } else if (IsKeyPressed(KEY_DOWN) ||
                           GamepadButtonPressed(GAMEPAD_BUTTON_LEFT_FACE_DOWN)) {
                    inventorySelection = inventorySelection < 8 ?
                        inventorySelection + 2 : inventorySelection - 8;
                } else if ((IsKeyPressed(KEY_LEFT) ||
                            GamepadButtonPressed(GAMEPAD_BUTTON_LEFT_FACE_LEFT)) &&
                           inventorySelection % 2 == 1) {
                    inventorySelection--;
                } else if ((IsKeyPressed(KEY_RIGHT) ||
                            GamepadButtonPressed(GAMEPAD_BUTTON_LEFT_FACE_RIGHT)) &&
                           inventorySelection % 2 == 0) {
                    inventorySelection++;
                } else if (ActionPressed(KEY_ENTER,
                                         GAMEPAD_BUTTON_RIGHT_FACE_DOWN)) {
                    UseInventoryItem(&world, inventorySelection, &equippedVape,
                                     gameMessage, sizeof(gameMessage));
                    gameMessageUntil = GetTime() + 4.0;
                } else if (IsKeyPressed(KEY_U) ||
                           GamepadButtonPressed(GAMEPAD_BUTTON_RIGHT_TRIGGER_1)) {
                    UnequipYart(&equippedVape, &vapeInhaleTime, &vapeHitTimer,
                                &vapeBlockedUntilRelease, gameMessage,
                                sizeof(gameMessage));
                    gameMessageUntil = GetTime() + 3.0;
                }
            } else if (phoneBlackChatOpen) {
                if (ActionPressed(KEY_B, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT)) {
                    phoneBlackChatOpen = false;
                } else if (ActionPressed(KEY_C, GAMEPAD_BUTTON_RIGHT_FACE_UP) ||
                           ActionPressed(KEY_E,
                                         GAMEPAD_BUTTON_RIGHT_FACE_LEFT)) {
                    phoneMapOpen = false;
                    phoneBlackChatOpen = false;
                    DisableCursor();
                } else if (ActionPressed(KEY_ENTER,
                                         GAMEPAD_BUTTON_RIGHT_FACE_DOWN)) {
                    TextDealer(&world, &player, gameMessage,
                               sizeof(gameMessage));
                    gameMessageUntil = GetTime() + 4.0;
                }
            } else if (phoneMapOpen) {
                if (ActionPressed(KEY_C, GAMEPAD_BUTTON_RIGHT_FACE_UP) ||
                    ActionPressed(KEY_E, GAMEPAD_BUTTON_RIGHT_FACE_LEFT)) {
                    phoneMapOpen = false;
                    DisableCursor();
                } else if (ActionPressed(KEY_B,
                                         GAMEPAD_BUTTON_RIGHT_FACE_RIGHT)) {
                    phoneBlackChatOpen = true;
                }
            } else if (ActionPressed(KEY_G, GAMEPAD_BUTTON_MIDDLE_LEFT)) {
                questMenuOpen = !questMenuOpen;
                questHintActive = false;
            } else if (ActionPressed(KEY_C, GAMEPAD_BUTTON_RIGHT_FACE_UP)) {
                phoneMapOpen = true;
                EnableCursor();
            } else if (questMenuOpen) {
                if (ActionPressed(KEY_ENTER,
                                  GAMEPAD_BUTTON_RIGHT_FACE_DOWN) &&
                    world.activeQuest < 0 &&
                    world.questStage < CITY_QUEST_COUNT &&
                    world.questCooldownRemaining <= 0.0f) {
                    world.activeQuest = world.questStage;
                    snprintf(gameMessage, sizeof(gameMessage), "Quest accepted: %s",
                             cityQuests[world.activeQuest].name);
                    gameMessageUntil = GetTime() + 4.0;
                    questMenuOpen = false;
                }
            } else {
                float previousX = player.position.x;
                float previousZ = player.position.z;
                PlayerUpdate(&player, &world, deltaTime,
                             settings.forwardKey, settings.backwardKey,
                             settings.leftKey, settings.rightKey, settings.jumpKey,
                             settings.crouchKey);
                const WorldBuilding *occupiedBuilding =
                    FindOccupiedBuilding(&world, &player);
                const float attemptedMoveX = player.position.x - previousX;
                const float attemptedMoveZ = player.position.z - previousZ;
                if (!player.drivingVehicle && occupiedBuilding != NULL &&
                    IsMovementInputActive(&settings) &&
                    fabsf(attemptedMoveX) + fabsf(attemptedMoveZ) < 0.01f &&
                    fabsf(player.verticalVelocity) < 0.1f) {
                    stuckTimer += deltaTime;
                    if (stuckTimer >= 3.0f) {
                        Vector3 outside;
                        if (PlayerFindExteriorPosition(&world, occupiedBuilding,
                                                       player.position, &outside)) {
                            player.position = outside;
                            player.verticalVelocity = 0.0f;
                            player.knockbackX = 0.0f;
                            player.knockbackZ = 0.0f;
                            PlayerUpdateCamera(&player);
                            previousX = player.position.x;
                            previousZ = player.position.z;
                            SetGameMessage(gameMessage, sizeof(gameMessage),
                                           "You were stuck inside. Moved outside the building.");
                            gameMessageUntil = GetTime() + 4.0;
                        }
                        stuckTimer = 0.0f;
                    }
                } else {
                    stuckTimer = 0.0f;
                }
                if (ActionPressed(KEY_E, GAMEPAD_BUTTON_RIGHT_FACE_LEFT)) {
                    if (player.drivingVehicle) {
                        HandleInteraction(&world, &player, gameMessage,
                                          sizeof(gameMessage));
                    } else {
                        const int parkedType =
                            FindNearestParkedVehicle(&player, 2.5f);
                        if (parkedType >= 0) {
                            ParkedVehicle *vehicle =
                                &player.parkedVehicles[parkedType];
                            player.position = vehicle->position;
                            player.yaw = vehicle->yaw;
                            vehicle->parked = false;
                            player.vehicleType = parkedType;
                            player.drivingVehicle = true;
                            world.selectedVehicleType = parkedType;
                            PlayerUpdateCamera(&player);
                            SetGameMessage(gameMessage, sizeof(gameMessage),
                                           "You entered your parked vehicle.");
                        } else {
                            const int nearbyStore = FindNearestStore(
                                &world, &player, 5.0f);
                            const float dealerDx =
                                player.position.x - world.dealerMeetX;
                            const float dealerDz =
                                player.position.z - world.dealerMeetZ;
                            const bool nearbyDealer = world.dealerArrived &&
                                dealerDx * dealerDx + dealerDz * dealerDz <=
                                3.5f * 3.5f;
                            char prompt[128];
                            const bool otherInteraction = GetInteractionPrompt(
                                &world, &player, prompt, sizeof(prompt)) &&
                                nearbyStore < 0;
                            if (nearbyDealer) {
                                shopMenuBuilding = -2;
                                shopSelection = 0;
                                shopMenuOpen = true;
                            } else if (nearbyStore >= 0) {
                                const WorldBuilding *shop =
                                    &world.buildings[nearbyStore];
                                if (!IsInsideStore(shop, &player)) {
                                    SetGameMessage(gameMessage,
                                        sizeof(gameMessage),
                                        "Go inside the store before shopping.");
                                    gameMessageUntil = GetTime() + 3.0;
                                } else {
                                    const int hour =
                                        (int)(world.timeOfDayMinutes / 60.0);
                                    if ((hour < 6 || hour >= shop->closeHour) &&
                                        !world.hasMasterKey) {
                                        SetGameMessage(gameMessage,
                                            sizeof(gameMessage),
                                            "This store is closed. The Plug's key opens it.");
                                        gameMessageUntil = GetTime() + 4.0;
                                    } else {
                                        shopMenuBuilding = nearbyStore;
                                        shopSelection = 0;
                                        shopMenuOpen = true;
                                    }
                                }
                            } else if (otherInteraction) {
                                HandleInteraction(&world, &player, gameMessage,
                                                  sizeof(gameMessage));
                            } else {
                                inventoryOpen = true;
                                EnableCursor();
                            }
                        }
                    }
                    gameMessageUntil = GetTime() + 4.0;
                }
                if (ActionPressed(KEY_F, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT)) {
                    meleeSwingWeapon = GetMeleeWeapon(&world);
                    meleeSwingTimer = 0.38f;
                    HandlePunch(&world, &player, gameMessage, sizeof(gameMessage));
                    GameAudioPlay(&audio, GAME_SOUND_PUNCH, 0.55f,
                                  (float)GetRandomValue(88, 114) / 100.0f);
                    gameMessageUntil = GetTime() + 4.0;
                }
                if (ActionPressed(KEY_H, GAMEPAD_BUTTON_RIGHT_TRIGGER_1) &&
                    world.foodCount > 0 &&
                    world.health < 100) {
                    for (int slot = 0; slot < WORLD_INVENTORY_SLOTS; slot++) {
                        if (world.inventory[slot].item != ITEM_FOOD ||
                            world.inventory[slot].count == 0) continue;
                        UseInventoryItem(&world, slot, &equippedVape,
                                         gameMessage, sizeof(gameMessage));
                        break;
                    }
                    gameMessageUntil = GetTime() + 4.0;
                }
                const bool vaping = IsVape(equippedVape) &&
                    WorldInventoryCount(&world, equippedVape) > 0 &&
                    IsMouseButtonDown(MOUSE_BUTTON_LEFT) &&
                    !vapeBlockedUntilRelease;
                if (vaping) {
                    if (vapeInhaleTime <= 0.0f) {
                        vapeHitCounter = 0;
                        GameAudioPlay(&audio, GAME_SOUND_VAPE, 0.18f,
                            equippedVape == ITEM_VAPE_STRONG ? 0.78f :
                            equippedVape == ITEM_VAPE_MEDIUM ? 0.92f : 1.05f);
                    }
                    vapeInhaleTime += deltaTime;
                    vapeHitTimer += deltaTime;
                    while (vapeHitTimer >= 1.0f && vapeHitCounter < 10) {
                        vapeHitTimer -= 1.0f;
                        vapeHitCounter++;
                        vapeHitTimes[vapeHitCursor] = GetTime();
                        vapeHitCursor = (vapeHitCursor + 1) % 32;
                        if (vapeHitCount < 32) vapeHitCount++;
                        int recentHits = 0;
                        for (int hit = 0; hit < vapeHitCount; hit++) {
                            if (GetTime() - vapeHitTimes[hit] < 60.0) recentHits++;
                        }
                        if (recentHits > 5 && vapeCoughTimer <= 0.0f) {
                            vapeCoughTimer = 1.8f;
                            GameAudioPlay(&audio, GAME_SOUND_COUGH, 0.55f, 1.0f);
                            SetGameMessage(gameMessage, sizeof(gameMessage),
                                           "broski ur lungs dying");
                            gameMessageUntil = GetTime() + 2.0;
                        }
                    }
                    if (vapeInhaleTime >= 10.0f) {
                        vapeInhaleTime = 0.0f;
                        vapeHitTimer = 0.0f;
                        vapeBlockedUntilRelease = true;
                        vapeCoughTimer = 1.8f;
                        GameAudioPlay(&audio, GAME_SOUND_COUGH, 0.6f, 0.92f);
                        GameAudioPlay(&audio, GAME_SOUND_VAPE, 0.28f, 0.86f);
                        AddVapeCloud(vapeClouds, &nextVapeCloud, &player,
                                     equippedVape);
                        if (IsVape(equippedVape)) {
                            StartYartHallucination(&world, equippedVape);
                        }
                        SetGameMessage(gameMessage, sizeof(gameMessage),
                                       "BLINKER");
                        gameMessageUntil = GetTime() + 3.0;
                    }
                } else if (vapeInhaleTime > 0.0f) {
                    AddVapeCloud(vapeClouds, &nextVapeCloud, &player,
                                 equippedVape);
                    if (IsVape(equippedVape)) {
                        StartYartHallucination(&world, equippedVape);
                    }
                    GameAudioPlay(&audio, GAME_SOUND_VAPE, 0.25f, 0.84f);
                    vapeInhaleTime = 0.0f;
                    vapeHitTimer = 0.0f;
                }
                if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                    vapeBlockedUntilRelease = false;
                }
                vapeCoughTimer = fmaxf(0.0f, vapeCoughTimer - deltaTime);
                for (int cloud = 0; cloud < 8; cloud++) {
                    if (vapeClouds[cloud].age > 0.0f) {
                        vapeClouds[cloud].age += deltaTime;
                        if (vapeClouds[cloud].age >= 4.0f) {
                            vapeClouds[cloud].age = 0.0f;
                        }
                    }
                }
                char beforeTimeMessage[sizeof(gameMessage)];
                snprintf(beforeTimeMessage, sizeof(beforeTimeMessage), "%s",
                         gameMessage);
                WorldAdvanceTime(&world, deltaTime);
                if (world.hallucinationUntilMinutes <= world.elapsedGameMinutes) {
                    world.hallucinationUntilMinutes = 0.0;
                    world.hallucinationTier = 0;
                }
                UpdateSchoolRecord(&world);
                EnforceSchoolArrival(&world, &player,
                                     gameMessage, sizeof(gameMessage));
                UpdateDealerDelivery(&world, gameMessage, sizeof(gameMessage));
                if (strcmp(beforeTimeMessage, gameMessage) != 0) {
                    gameMessageUntil = GetTime() + 4.0;
                }
                WorldUpdateActors(&world, deltaTime);
                const double distanceMoved = sqrt(
                    (double)(player.position.x - previousX) *
                    (double)(player.position.x - previousX) +
                    (double)(player.position.z - previousZ) *
                    (double)(player.position.z - previousZ));
                world.distanceTravelled += distanceMoved;
                footstepTimer -= deltaTime;
                if (distanceMoved > 0.025 && !player.drivingVehicle &&
                    footstepTimer <= 0.0f) {
                    GameAudioPlay(&audio, GAME_SOUND_FOOTSTEP, 0.34f,
                        (float)GetRandomValue(80, 122) / 100.0f);
                    footstepTimer = (float)GetRandomValue(37, 52) / 100.0f;
                }
                passingCarSoundTimer -= deltaTime;
                if (passingCarSoundTimer <= 0.0f) {
                    for (int index = 0; index < WorldGetTrafficCount(&world); index++) {
                        const WorldTrafficCar *car = &world.traffic[index];
                        const float dx = player.position.x - car->x;
                        const float dz = player.position.z - car->z;
                        if (dx * dx + dz * dz >= 100.0f) continue;
                        GameAudioPlay(&audio, GAME_SOUND_CAR, 0.32f,
                                      0.85f + car->speed * 0.02f);
                        passingCarSoundTimer = 1.0f;
                        break;
                    }
                }
                char previousMessage[sizeof(gameMessage)];
                snprintf(previousMessage, sizeof(previousMessage), "%s", gameMessage);
                if (world.generatorVersion >= 5) {
                    UpdateQuestProgress(&world, &player, gameMessage,
                                        sizeof(gameMessage));
                }
                if (strcmp(previousMessage, gameMessage) != 0) {
                    gameMessageUntil = GetTime() + 4.0;
                }

                if (world.generatorVersion >= 4) {
                    for (int index = 0; index < world.buildingCount; index++) {
                        if (!world.hasRoofKey &&
                            WorldIsPlayerOnAccessibleRoof(&world, index,
                                player.position.x, player.position.y,
                                player.position.z)) {
                            world.visitedRoof = true;
                            StartCrime(&world, &player, true);
                        }
                    }
                }

                carDamageCooldown -= deltaTime;
                if (carDamageCooldown <= 0.0f && !player.drivingVehicle) {
                    for (int index = 0; index < WorldGetTrafficCount(&world); index++) {
                        const WorldTrafficCar *car = &world.traffic[index];
                        const float deltaX = player.position.x - car->x;
                        const float deltaZ = player.position.z - car->z;
                        const float halfLength = car->horizontal ? 2.1f : 1.1f;
                        const float halfWidth = car->horizontal ? 1.1f : 2.1f;
                        if (fabsf(deltaX) < halfLength + 0.45f &&
                            fabsf(deltaZ) < halfWidth + 0.45f &&
                            player.position.y <
                                (float)WorldGetSurfaceHeight(&world,
                                    (int)car->x, (int)car->z) + 3.2f &&
                            player.position.y >
                                (float)WorldGetSurfaceHeight(&world,
                                    (int)car->x, (int)car->z) - 0.1f) {
                            const float directionX = car->horizontal ? 1.0f : 0.0f;
                            const float directionZ = car->horizontal ? 0.0f : 1.0f;
                            player.position.x = car->x +
                                directionX * (halfLength + 0.8f);
                            player.position.z = car->z +
                                directionZ * (halfLength + 0.8f);
                            player.knockbackX = directionX * 9.0f;
                            player.knockbackZ = directionZ * 9.0f;
                            player.verticalVelocity = 3.3f;
                            PlayerUpdateCamera(&player);
                            world.health -= 60;
                            if (world.health < 0) world.health = 0;
                            carDamageCooldown = 1.2f;
                            GameAudioPlay(&audio, GAME_SOUND_PUNCH, 0.9f, 0.62f);
                            SetGameMessage(gameMessage, sizeof(gameMessage),
                                           "Car impact! -60 health.");
                            gameMessageUntil = GetTime() + 3.0;
                            break;
                        }
                    }
                }

                bool arrested = false;
                UpdatePolice(&world, &player, deltaTime, gameMessage,
                             sizeof(gameMessage), &arrested);
                if (world.crimeWarningTimer > 0.0f) {
                    snprintf(gameMessage, sizeof(gameMessage),
                             "WITNESS! Leave their sight: %.1f s",
                             world.crimeWarningTimer);
                    gameMessageUntil = GetTime() + 0.2;
                }
                if (arrested) {
                    HandleArrest(&world, &player, gameMessage,
                                 sizeof(gameMessage));
                    gameMessageUntil = GetTime() + 5.0;
                } else if (world.health <= 0) {
                    HandleDeath(&world, &player, gameMessage,
                                sizeof(gameMessage));
                    deathScreenTimer = 3.0f;
                    gameMessageUntil = GetTime() + 5.0;
                }
                if (GetTime() - lastAutosaveTime >= AUTOSAVE_INTERVAL_SECONDS) {
                    SaveWorldFiles(&world, &player, &worldSaved);
                    lastAutosaveTime = GetTime();
                }
            }
        } else if (screen == SCREEN_SETTINGS) {
            if (waitingForKey != BINDING_NONE) {
                const int pressedKey = GetKeyPressed();
                if (pressedKey != KEY_NULL) {
                    if (pressedKey == KEY_ESCAPE) {
                        waitingForKey = BINDING_NONE;
                        snprintf(settingsMessage, sizeof(settingsMessage),
                                 "Key assignment cancelled.");
                    } else if (KeyIsUsed(&settings, pressedKey, waitingForKey)) {
                        snprintf(settingsMessage, sizeof(settingsMessage),
                                 "%s is already assigned.", GetKeyLabel(pressedKey));
                    } else {
                        int *key = GetBinding(&settings, waitingForKey);
                        if (key != NULL) *key = pressedKey;
                        TraceLog(LOG_INFO, "%s key changed to %s",
                                 bindingNames[waitingForKey], GetKeyLabel(pressedKey));
                        SettingsSave(&settings, SETTINGS_PATH);
                        waitingForKey = BINDING_NONE;
                        settingsMessage[0] = '\0';
                    }
                }
            } else if (ActionPressed(KEY_ESCAPE,
                                     GAMEPAD_BUTTON_MIDDLE_RIGHT)) {
                screen = SCREEN_MENU;
            }
        } else if (screen == SCREEN_WORLDS &&
                   ActionPressed(KEY_ESCAPE, GAMEPAD_BUTTON_MIDDLE_RIGHT)) {
            screen = SCREEN_MENU;
            deleteConfirmation = false;
        }

        GameAudioUpdateAmbience(&audio,
            screen == SCREEN_GAME && worldReady &&
                WorldGetWeather(&world) == WEATHER_RAIN,
            screen == SCREEN_GAME && worldReady && world.policeActive);

        if (deleteWorldRequested) {
            int deletedLatest = 0;
            if (WorldDeleteSaved("worlds", AUTOSAVE_PATH, pendingDeleteSeed,
                                 &deletedLatest)) {
                TraceLog(LOG_INFO, "Deleted world seed %d", pendingDeleteSeed);
                if (deletedLatest > 0) worldSaved = false;
                if (worldReady && world.seed == pendingDeleteSeed) worldReady = false;
                savedWorldCount = WorldListSavedSeeds("worlds", savedWorldSeeds,
                                                      MAX_SAVED_WORLDS);
                if (worldListOffset >= savedWorldCount) {
                    worldListOffset = savedWorldCount > 0 ?
                                      savedWorldCount - 1 : 0;
                }
            } else {
                TraceLog(LOG_ERROR, "Could not delete world seed %d",
                         pendingDeleteSeed);
                if (deletedLatest == -1) {
                    savedWorldCount = WorldListSavedSeeds("worlds", savedWorldSeeds,
                                                          MAX_SAVED_WORLDS);
                    if (worldListOffset >= savedWorldCount) {
                        worldListOffset = savedWorldCount > 0 ?
                                          savedWorldCount - 1 : 0;
                    }
                }
            }
            deleteWorldRequested = false;
            deleteConfirmation = false;
        }

        if (loadWorldRequested) {
            char savePath[128];
            snprintf(savePath, sizeof(savePath), "worlds/world-%d.vxl", selectedSeed);
            if (WorldLoad(&world, savePath) &&
                WorldRendererBuild(&renderer, &world, settings.graphicsQuality)) {
                worldReady = true;
                seed = world.seed;
                tutorialActive = false;
                questHintActive = false;
                worldSaved = WorldSave(&world, AUTOSAVE_PATH);
                if (!worldSaved) {
                    TraceLog(LOG_ERROR, "Could not update latest-world autosave at %s",
                             AUTOSAVE_PATH);
                }
                PlayerSpawn(&player, &world);
                deathScreenTimer = 0.0f;
                screen = SCREEN_GAME;
                DisableCursor();
                TraceLog(LOG_INFO, "Loaded world seed %d from %s", seed, savePath);
            } else {
                TraceLog(LOG_ERROR, "Could not load world from %s", savePath);
                savedWorldCount = WorldListSavedSeeds("worlds", savedWorldSeeds,
                                                      MAX_SAVED_WORLDS);
                screen = SCREEN_WORLDS;
            }
            loadWorldRequested = false;
        }

        if (continueWorld && worldReady) {
            PlayerSpawn(&player, &world);
            deathScreenTimer = 0.0f;
            screen = SCREEN_GAME;
            continueWorld = false;
            DisableCursor();
            lastAutosaveTime = GetTime();
            TraceLog(LOG_INFO, "Continuing world seed %d", world.seed);
        }

        if (generateWorld) {
            seed = (int)time(NULL) ^ GetRandomValue(0, 1000000000);
            WorldGenerate(&world, seed);
            generateWorld = false;
            if (!WorldRendererBuild(&renderer, &world, settings.graphicsQuality)) {
                TraceLog(LOG_ERROR, "Could not build meshes for generated world");
                worldReady = false;
                worldSaved = false;
                screen = SCREEN_MENU;
                continue;
            }

            PlayerSpawn(&player, &world);
            deathScreenTimer = 0.0f;
            worldReady = true;
            screen = SCREEN_GAME;
            DisableCursor();
            tutorialActive = true;
            questHintActive = false;
            tutorialStep = 0;
            lastAutosaveTime = GetTime();
            int minimumHeight = WORLD_HEIGHT;
            int maximumHeight = 0;
            for (int z = 0; z < WorldGetDepth(&world); z++) {
                for (int x = 0; x < WorldGetWidth(&world); x++) {
                    const int height = WorldGetSurfaceHeight(&world, x, z);
                    if (height < minimumHeight) minimumHeight = height;
                    if (height > maximumHeight) maximumHeight = height;
                }
            }
            TraceLog(LOG_INFO, "Generated %d contiguous chunks (%dx%d blocks), seed %d",
                     WorldGetChunkCount(&world), WorldGetWidth(&world),
                     WorldGetDepth(&world), seed);
            TraceLog(LOG_INFO, "Filled %d terrain columns; surface heights %d-%d blocks",
                     WorldGetWidth(&world) * WorldGetDepth(&world),
                     minimumHeight, maximumHeight);
            SaveWorldFiles(&world, &player, &worldSaved);
            savedWorldCount = WorldListSavedSeeds("worlds", savedWorldSeeds,
                                                  MAX_SAVED_WORLDS);
        }

        BeginDrawing();
        ClearBackground(worldReady ? GetSkyColor(&world) : (Color){ 23, 35, 46, 255 });

        if (screen == SCREEN_GAME && worldReady) {
            const float hallucinationIntensity =
                HallucinationIntensity(&world);
            const float rollStrength = world.hallucinationTier == 1 ?
                                       0.16f : 0.28f;
            const float rollWave =
                0.72f * sinf((float)GetTime() * 0.43f +
                             (float)world.seed * 0.001f) +
                0.28f * sinf((float)GetTime() * 0.91f);
            player.cameraRoll = rollStrength * rollWave *
                                hallucinationIntensity;
            PlayerUpdateCamera(&player);
            BeginMode3D(player.camera);
            float lightLevel = 0.42f + GetDaylight(&world) * 0.44f;
            const WorldWeather weather = WorldGetWeather(&world);
            if (weather == WEATHER_CLOUDY) lightLevel *= 0.9f;
            if (weather == WEATHER_RAIN) lightLevel *= 0.78f;
            WorldRendererDraw(&renderer, &world, &player.camera,
                              &player.position, lightLevel);
            DrawVapeClouds(vapeClouds);
            DrawHallucinations(&world, &player);
            DrawPlayerVehicle(&player);
            DrawClouds(&world, settings.graphicsQuality);
            EndMode3D();

            DrawHallucinationColorOverlay(&world);
            DrawMeleeSwing(meleeSwingTimer, meleeSwingWeapon);
            if (settings.showStats) DrawStats(&world, &player);
            DrawQuestOverlay(&world);
            DrawHealthHud(&world);
            DrawSchoolHud(&world);
            DrawGameTime(&world);
            DrawCityHud(&world, gameMessage, gameMessageUntil);
            DrawVapeHud(equippedVape, vapeInhaleTime, vapeCoughTimer);
            DrawHallucinationStatus(&world);
            if (vapeInhaleTime > 0.0f && equippedVape == ITEM_VAPE_MEDIUM) {
                DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                              (Color){ 70, 165, 190, 18 });
            } else if (vapeInhaleTime > 0.0f &&
                       equippedVape == ITEM_VAPE_STRONG) {
                DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(),
                              (Color){ 155, 75, 190, 34 });
            }
            if (!tutorialActive && !questMenuOpen && !inventoryOpen &&
                !phoneMapOpen && !phoneBlackChatOpen && !shopMenuOpen &&
                !adminTerminalOpen) {
                DrawInteractionPrompt(&world, &player);
            }
            if (WorldGetWeather(&world) == WEATHER_RAIN) {
                DrawRain(settings.graphicsQuality);
            }
            if (tutorialActive) DrawTutorialOverlay(tutorialStep);
            if (questHintActive && !tutorialActive && !questMenuOpen &&
                !inventoryOpen && !phoneMapOpen && !shopMenuOpen) {
                DrawQuestKeyHint();
            }
            if (questMenuOpen && DrawQuestMenu(&world)) {
                SkipActiveQuest(&world, gameMessage, sizeof(gameMessage));
                gameMessageUntil = GetTime() + 4.0;
            }
            if (inventoryOpen &&
                DrawInventoryMenu(&world, inventorySelection)) {
                UnequipYart(&equippedVape, &vapeInhaleTime, &vapeHitTimer,
                            &vapeBlockedUntilRelease, gameMessage,
                            sizeof(gameMessage));
                gameMessageUntil = GetTime() + 3.0;
            }
            if (phoneMapOpen && !phoneBlackChatOpen &&
                DrawPhoneMap(&world, &player)) {
                phoneBlackChatOpen = true;
            }
            if (phoneBlackChatOpen &&
                DrawBlackChat(&world, &player)) {
                TextDealer(&world, &player, gameMessage, sizeof(gameMessage));
                gameMessageUntil = GetTime() + 4.0;
            }
            if (shopMenuOpen) {
                const WorldBuildingKind shopKind = shopMenuBuilding == -2 ?
                    BUILDING_SKETCHY_DEALER :
                    shopMenuBuilding >= 0 &&
                    shopMenuBuilding < world.buildingCount ?
                    world.buildings[shopMenuBuilding].kind : BUILDING_GENERAL_STORE;
                DrawShopMenu(&world, shopKind, shopSelection);
            }
            if (adminTerminalOpen) {
                DrawAdminTerminal(adminAuthenticated, adminInput, adminMessage);
            }
            DrawCircle(GetScreenWidth() / 2, GetScreenHeight() / 2, 3.0f, RAYWHITE);
            if (deathScreenTimer > 0.0f) DrawDeathScreen(deathScreenTimer);
        } else if (screen == SCREEN_SETTINGS) {
            DrawSettings(&settings, &screen, &waitingForKey, settingsMessage);
        } else if (screen == SCREEN_WORLDS) {
            DrawWorldSelection(savedWorldSeeds, savedWorldCount, &worldListOffset,
                               &selectedSeed, &loadWorldRequested,
                               &pendingDeleteSeed, &deleteConfirmation,
                               &deleteWorldRequested, &screen);
        } else {
            DrawMenu(&settings, &screen, worldSaved, &continueWorld,
                     &generateWorld, &quitRequested);
        }

        EndDrawing();
        if (worldReady && settings.graphicsQuality != qualityAtFrameStart) {
            if (!WorldRendererBuild(&renderer, &world,
                                    settings.graphicsQuality)) {
                TraceLog(LOG_ERROR, "Could not rebuild city textures for quality %s",
                         GetGraphicsQualityName(settings.graphicsQuality));
                worldReady = false;
                worldSaved = false;
            }
        }
        if (quitRequested) break;
    }

    SettingsSave(&settings, SETTINGS_PATH);
    if (worldReady) SaveWorldFiles(&world, &player, &worldSaved);
    DiscordPresenceClose(&discordPresence);
    WorldRendererUnload(&renderer);
    GameAudioUnload(&audio);
    CloseWindow();
    return EXIT_SUCCESS;
}
