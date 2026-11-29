#include "renderer.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct FaceBuilder {
    float *vertices;
    float *texcoords;
    float *normals;
    unsigned short *indices;
    int vertexCount;
    int indexCount;
    int vertexCapacity;
} FaceBuilder;

static bool ReserveFace(FaceBuilder *builder)
{
    if (builder->vertexCount + 4 <= builder->vertexCapacity) return true;

    int capacity = builder->vertexCapacity == 0 ? 256 : builder->vertexCapacity * 2;
    if (capacity > 65532) capacity = 65532;
    if (capacity < builder->vertexCount + 4) return false;

    float *vertices = realloc(builder->vertices, (size_t)capacity * 3 * sizeof(float));
    if (vertices == NULL) return false;
    builder->vertices = vertices;

    float *texcoords = realloc(builder->texcoords, (size_t)capacity * 2 * sizeof(float));
    if (texcoords == NULL) return false;
    builder->texcoords = texcoords;

    float *normals = realloc(builder->normals, (size_t)capacity * 3 * sizeof(float));
    if (normals == NULL) return false;
    builder->normals = normals;

    const size_t indexCapacity = (size_t)capacity / 4 * 6;
    unsigned short *indices = realloc(builder->indices,
                                      indexCapacity * sizeof(unsigned short));
    if (indices == NULL) return false;
    builder->indices = indices;
    builder->vertexCapacity = capacity;
    return true;
}

static bool IsRenderProp(BlockType type)
{
    return type == BLOCK_BED || type == BLOCK_TREE || type == BLOCK_LEAF ||
           type == BLOCK_BENCH || type == BLOCK_REGISTER ||
           type == BLOCK_FURNITURE || type == BLOCK_ELEVATOR;
}

static bool CollectRenderProps(WorldRenderer *renderer, const World *world)
{
    const int width = WorldGetWidth(world);
    const int depth = WorldGetDepth(world);
    size_t capacity = 0;
    for (int z = 0; z < depth; z++) {
        for (int x = 0; x < width; x++) {
            const int height = WorldGetColumnHeight(world, x, z);
            for (int y = 0; y <= height; y++) {
                const BlockType type = WorldGetBlock(world, x, y, z);
                if (!IsRenderProp(type)) continue;
                if (renderer->propCount == capacity) {
                    const size_t nextCapacity = capacity == 0 ? 128 : capacity * 2;
                    RenderProp *props = realloc(renderer->props,
                        nextCapacity * sizeof(*renderer->props));
                    if (props == NULL) return false;
                    renderer->props = props;
                    capacity = nextCapacity;
                }
                renderer->props[renderer->propCount++] =
                    (RenderProp){ x, y, z, type };
            }
        }
    }
    return true;
}

static bool AppendFace(FaceBuilder *builder, const float *positions,
                       const float normal[3])
{
    if (!ReserveFace(builder)) return false;

    static const float uv[4][2] = {
        { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f }
    };
    const unsigned short first = (unsigned short)builder->vertexCount;
    for (int vertex = 0; vertex < 4; vertex++) {
        const int positionOffset = (builder->vertexCount + vertex) * 3;
        const int texcoordOffset = (builder->vertexCount + vertex) * 2;
        memcpy(&builder->vertices[positionOffset], &positions[vertex * 3],
               3 * sizeof(float));
        memcpy(&builder->texcoords[texcoordOffset], uv[vertex], 2 * sizeof(float));
        memcpy(&builder->normals[positionOffset], normal, 3 * sizeof(float));
    }

    builder->indices[builder->indexCount++] = first;
    builder->indices[builder->indexCount++] = (unsigned short)(first + 1);
    builder->indices[builder->indexCount++] = (unsigned short)(first + 2);
    builder->indices[builder->indexCount++] = first;
    builder->indices[builder->indexCount++] = (unsigned short)(first + 2);
    builder->indices[builder->indexCount++] = (unsigned short)(first + 3);
    builder->vertexCount += 4;
    return true;
}

static void FreeBuilders(FaceBuilder (*builders)[BLOCK_TYPE_COUNT], int count)
{
    if (builders == NULL) return;
    for (int index = 0; index < count; index++) {
        for (int type = 0; type < BLOCK_TYPE_COUNT; type++) {
            FaceBuilder *builder = &builders[index][type];
            free(builder->vertices);
            free(builder->texcoords);
            free(builder->normals);
            free(builder->indices);
            memset(builder, 0, sizeof(*builder));
        }
    }
}

static Texture2D LoadBlockTexture(BlockType type, int quality);

static bool StoreFaceBuilder(WorldRenderer *renderer, FaceBuilder *builder,
                             Model *model, BlockType type)
{
    Mesh mesh = { 0 };
    mesh.vertexCount = builder->vertexCount;
    mesh.triangleCount = builder->indexCount / 3;
    mesh.vertices = builder->vertices;
    mesh.texcoords = builder->texcoords;
    mesh.normals = builder->normals;
    mesh.indices = builder->indices;
    UploadMesh(&mesh, false);

    *model = LoadModelFromMesh(mesh);
    if (renderer->textures[type].id == 0) {
        renderer->textures[type] = LoadBlockTexture(type, renderer->quality);
    }
    SetMaterialTexture(&model->materials[0], MATERIAL_MAP_DIFFUSE,
                       renderer->textures[type]);

    builder->vertices = NULL;
    builder->texcoords = NULL;
    builder->normals = NULL;
    builder->indices = NULL;
    builder->vertexCount = 0;
    builder->indexCount = 0;
    builder->vertexCapacity = 0;
    return true;
}

static bool FlushFaceBuilder(WorldRenderer *renderer, int region, BlockType type,
                             FaceBuilder *builder)
{
    if (builder->vertexCount == 0) return true;
    if (renderer->modelCounts[region][type] >= MAX_REGION_MESHES) return false;
    const unsigned char meshIndex = renderer->modelCounts[region][type]++;
    Model *model = &renderer->models[region][type][meshIndex];
    return StoreFaceBuilder(renderer, builder, model, type);
}

static bool FlushInteriorFaceBuilder(WorldRenderer *renderer, int buildingIndex,
                                     BlockType type, FaceBuilder *builder)
{
    if (builder->vertexCount == 0) return true;
    const int builderIndex = buildingIndex * BLOCK_TYPE_COUNT + type;
    if (renderer->interiorModelCounts[builderIndex] >= MAX_REGION_MESHES) {
        return false;
    }
    const unsigned char meshIndex = renderer->interiorModelCounts[builderIndex]++;
    Model *model = &renderer->interiorModels[
        builderIndex * MAX_REGION_MESHES + meshIndex];
    return StoreFaceBuilder(renderer, builder, model, type);
}

static int FindInteriorBuilding(const World *world, const int *buildingMap,
                                int x, int y, int z)
{
    if (x < 0 || z < 0 || x >= WorldGetWidth(world) ||
        z >= WorldGetDepth(world)) return -1;
    const int mapped = buildingMap[z * WorldGetWidth(world) + x];
    if (mapped == 0) return -1;
    const int index = mapped - 1;
    const WorldBuilding *building = &world->buildings[index];
    const int roofY = building->baseHeight + building->stories * 4;
    return y >= building->baseHeight && y < roofY ? index : -1;
}

static bool BuildBlockFaces(FaceBuilder (*builders)[BLOCK_TYPE_COUNT],
                            FaceBuilder (*interiorBuilders)[BLOCK_TYPE_COUNT],
                            WorldRenderer *renderer, const World *world)
{
    static const int neighborOffsets[6][3] = {
        { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 },
        { 0, 0, -1 }, { 1, 0, 0 }, { -1, 0, 0 }
    };
    static const float normals[6][3] = {
        { 0.0f, 1.0f, 0.0f }, { 0.0f, -1.0f, 0.0f },
        { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, -1.0f },
        { 1.0f, 0.0f, 0.0f }, { -1.0f, 0.0f, 0.0f }
    };

    const int width = WorldGetWidth(world);
    const int depth = WorldGetDepth(world);
    int *buildingMap = calloc((size_t)width * (size_t)depth,
                              sizeof(*buildingMap));
    if (buildingMap == NULL) return false;
    for (int index = 0; index < world->buildingCount; index++) {
        const WorldBuilding *building = &world->buildings[index];
        for (int z = building->originZ + 1;
             z < building->originZ + building->size - 1; z++) {
            for (int x = building->originX + 1;
                 x < building->originX + building->size - 1; x++) {
                if (x >= 0 && z >= 0 && x < width && z < depth) {
                    buildingMap[z * width + x] = index + 1;
                }
            }
        }
    }

    for (int z = 0; z < WorldGetDepth(world); z++) {
        for (int x = 0; x < WorldGetWidth(world); x++) {
            const int columnHeight = WorldGetColumnHeight(world, x, z);
            for (int y = 0; y <= columnHeight; y++) {
                const BlockType type = WorldGetBlock(world, x, y, z);
                if (type <= BLOCK_AIR || type >= BLOCK_TYPE_COUNT) continue;
                if (type == BLOCK_STAIRS || type == BLOCK_DOOR ||
                    IsRenderProp(type)) continue;
                const int buildingIndex =
                    FindInteriorBuilding(world, buildingMap, x, y, z);
                const int region = (z / RENDER_REGION_SIZE) *
                                   RENDER_REGIONS_PER_AXIS +
                                   x / RENDER_REGION_SIZE;

                for (int face = 0; face < 6; face++) {
                    if (face == 1 && y == 0) continue;
                    const BlockType neighbor = WorldGetBlock(world,
                        x + neighborOffsets[face][0],
                        y + neighborOffsets[face][1],
                        z + neighborOffsets[face][2]);
                    if (neighbor != BLOCK_AIR &&
                        !(neighbor == BLOCK_WATER && type != BLOCK_WATER)) {
                        continue;
                    }

                    const float x0 = (float)x;
                    const float x1 = x0 + 1.0f;
                    const float y0 = (float)y;
                    const float y1 = y0 + 1.0f;
                    const float z0 = (float)z;
                    const float z1 = z0 + 1.0f;
                    float positions[4][3];

                    switch (face) {
                        case 0:
                            positions[0][0] = x0; positions[0][1] = y1; positions[0][2] = z0;
                            positions[1][0] = x0; positions[1][1] = y1; positions[1][2] = z1;
                            positions[2][0] = x1; positions[2][1] = y1; positions[2][2] = z1;
                            positions[3][0] = x1; positions[3][1] = y1; positions[3][2] = z0;
                            break;
                        case 1:
                            positions[0][0] = x0; positions[0][1] = y0; positions[0][2] = z0;
                            positions[1][0] = x1; positions[1][1] = y0; positions[1][2] = z0;
                            positions[2][0] = x1; positions[2][1] = y0; positions[2][2] = z1;
                            positions[3][0] = x0; positions[3][1] = y0; positions[3][2] = z1;
                            break;
                        case 2:
                            positions[0][0] = x0; positions[0][1] = y0; positions[0][2] = z1;
                            positions[1][0] = x1; positions[1][1] = y0; positions[1][2] = z1;
                            positions[2][0] = x1; positions[2][1] = y1; positions[2][2] = z1;
                            positions[3][0] = x0; positions[3][1] = y1; positions[3][2] = z1;
                            break;
                        case 3:
                            positions[0][0] = x0; positions[0][1] = y0; positions[0][2] = z0;
                            positions[1][0] = x0; positions[1][1] = y1; positions[1][2] = z0;
                            positions[2][0] = x1; positions[2][1] = y1; positions[2][2] = z0;
                            positions[3][0] = x1; positions[3][1] = y0; positions[3][2] = z0;
                            break;
                        case 4:
                            positions[0][0] = x1; positions[0][1] = y0; positions[0][2] = z0;
                            positions[1][0] = x1; positions[1][1] = y1; positions[1][2] = z0;
                            positions[2][0] = x1; positions[2][1] = y1; positions[2][2] = z1;
                            positions[3][0] = x1; positions[3][1] = y0; positions[3][2] = z1;
                            break;
                        default:
                            positions[0][0] = x0; positions[0][1] = y0; positions[0][2] = z0;
                            positions[1][0] = x0; positions[1][1] = y0; positions[1][2] = z1;
                            positions[2][0] = x0; positions[2][1] = y1; positions[2][2] = z1;
                            positions[3][0] = x0; positions[3][1] = y1; positions[3][2] = z0;
                            break;
                    }

                    FaceBuilder *builder = buildingIndex >= 0 ?
                        &interiorBuilders[buildingIndex][type] :
                        &builders[region][type];
                    if (builder->vertexCount + 4 > 65532) {
                        const bool flushed = buildingIndex >= 0 ?
                            FlushInteriorFaceBuilder(renderer, buildingIndex,
                                                     type, builder) :
                            FlushFaceBuilder(renderer, region, type, builder);
                        if (!flushed) {
                            free(buildingMap);
                            return false;
                        }
                    }
                    if (!AppendFace(builder, &positions[0][0], normals[face])) {
                        free(buildingMap);
                        return false;
                    }
                }
            }
        }
    }

    free(buildingMap);
    return true;
}

static unsigned int TextureHash(unsigned int value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

static Color TextureBaseColor(BlockType type)
{
    switch (type) {
        case BLOCK_GRASS: return (Color){ 84, 132, 64, 255 };
        case BLOCK_DIRT: return (Color){ 119, 82, 54, 255 };
        case BLOCK_STONE: return (Color){ 111, 116, 121, 255 };
        case BLOCK_WOOD: return (Color){ 112, 75, 45, 255 };
        case BLOCK_PLANK: return (Color){ 158, 116, 71, 255 };
        case BLOCK_GLASS: return (Color){ 175, 215, 230, 160 };
        case BLOCK_FURNITURE: return (Color){ 102, 66, 42, 255 };
        case BLOCK_ASPHALT: return (Color){ 48, 52, 57, 255 };
        case BLOCK_SIDEWALK: return (Color){ 158, 158, 151, 255 };
        case BLOCK_CROSSWALK: return (Color){ 221, 220, 205, 255 };
        case BLOCK_CONCRETE: return (Color){ 155, 164, 170, 255 };
        case BLOCK_BRICK: return (Color){ 139, 73, 58, 255 };
        case BLOCK_METAL: return (Color){ 82, 111, 137, 255 };
        case BLOCK_TREE: return (Color){ 104, 72, 44, 255 };
        case BLOCK_LEAF: return (Color){ 54, 112, 58, 255 };
        case BLOCK_BENCH: return (Color){ 123, 80, 46, 255 };
        case BLOCK_STAIRS: return (Color){ 128, 132, 135, 255 };
        case BLOCK_ELEVATOR: return (Color){ 92, 113, 127, 255 };
        case BLOCK_DOOR: return (Color){ 90, 63, 45, 205 };
        case BLOCK_REGISTER: return (Color){ 55, 59, 62, 255 };
        case BLOCK_BED: return (Color){ 104, 139, 173, 255 };
        case BLOCK_BARRIER: return (Color){ 115, 124, 132, 255 };
        case BLOCK_WATER: return (Color){ 58, 135, 174, 205 };
        default: return GRAY;
    }
}

static Color MakeTexturePixel(BlockType type, int x, int y, int size)
{
    const unsigned int hash = TextureHash((unsigned int)(x * 3418731287u) ^
                                          (unsigned int)(y * 1328979875u) ^
                                          (unsigned int)type * 0x9e3779b9u);
    const int noise = (int)(hash % 11u) - 5;
    Color color = TextureBaseColor(type);
    color.r = (unsigned char)((int)color.r + noise);
    color.g = (unsigned char)((int)color.g + noise);
    color.b = (unsigned char)((int)color.b + noise);

    if (type == BLOCK_WATER) {
        const float ripple = 14.0f *
            sinf((float)x * 0.62f + sinf((float)y * 0.31f) * 2.0f);
        color = (Color){ (unsigned char)(52.0f + ripple * 0.35f),
                         (unsigned char)(135.0f + ripple),
                         (unsigned char)(184.0f + ripple * 0.7f), 205 };
    } else if (type == BLOCK_BRICK &&
        (y % (size / 4) == 0 || (y % (size / 4) == size / 8 &&
                                  x % (size / 2) == 0))) {
        color = (Color){ 188, 177, 164, 255 };
    } else if (type == BLOCK_SIDEWALK && (x % (size / 2) == 0 ||
                                           y % (size / 2) == 0)) {
        color = (Color){ 120, 122, 120, 255 };
    } else if (type == BLOCK_CONCRETE && x % (size / 2) == 0) {
        color = (Color){ 132, 143, 150, 255 };
    } else if (type == BLOCK_METAL && (y % (size / 4) == 0 ||
                                        x % (size / 2) == 0)) {
        color = (Color){ 155, 176, 191, 255 };
    } else if ((type == BLOCK_WOOD || type == BLOCK_PLANK ||
                type == BLOCK_BENCH) && y % (size / 4) == 0) {
        color = (Color){ 76, 52, 35, 255 };
    } else if (type == BLOCK_GLASS && x % (size / 4) == 0) {
        color = (Color){ 225, 241, 247, 190 };
    }

    return color;
}

static Texture2D LoadBlockTexture(BlockType type, int quality)
{
    static const char *texturePaths[BLOCK_TYPE_COUNT] = {
        NULL, "assets/grass.png", "assets/dirt.png", "assets/stone.png",
        "assets/wood.png", "assets/plank.png", "assets/glass.png",
        "assets/furniture.png", "assets/asphalt.png", "assets/sidewalk.png",
        "assets/crosswalk.png", "assets/concrete.png", "assets/brick.png",
        "assets/metal.png", "assets/tree.png", "assets/leaves.png",
        "assets/bench.png", "assets/stairs.png", "assets/elevator.png",
        "assets/door.png", "assets/register.png", "assets/bed.png",
        "assets/barrier.png", "assets/water.png"
    };

    Texture2D texture = { 0 };
    if (texturePaths[type] != NULL && FileExists(texturePaths[type])) {
        texture = LoadTexture(texturePaths[type]);
    }

    if (texture.id == 0) {
        if (quality > 0) {
            const int size = quality >= 2 ? 32 : 16;
            Image image = GenImageColor(size, size, TextureBaseColor(type));
            Color *pixels = image.data;
            for (int y = 0; y < size; y++) {
                for (int x = 0; x < size; x++) {
                    pixels[y * size + x] = MakeTexturePixel(type, x, y, size);
                }
            }
            texture = LoadTextureFromImage(image);
            UnloadImage(image);
        } else {
            Image fallback = GenImageColor(2, 2, GRAY);
            texture = LoadTextureFromImage(fallback);
            UnloadImage(fallback);
        }
    }

    if (quality > 0) {
        GenTextureMipmaps(&texture);
        SetTextureFilter(texture, TEXTURE_FILTER_TRILINEAR);
    }
    return texture;
}

static const char *GetStoreSign(WorldBuildingKind kind)
{
    switch (kind) {
        case BUILDING_FOOD_SHOP: return "CITY MARKET";
        case BUILDING_VEHICLE_DEALERSHIP: return "METRO MOTORS";
        case BUILDING_WEAPON_SHOP: return "OUTDOOR SUPPLY";
        case BUILDING_GENERAL_STORE: return "CORNER GOODS";
        case BUILDING_SKETCHY_DEALER: return "THE PLUG";
        case BUILDING_SCHOOL: return "CITY PUBLIC SCHOOL";
        default: return NULL;
    }
}

static Texture2D LoadStoreSign(WorldBuildingKind kind)
{
    const char *label = GetStoreSign(kind);
    if (label == NULL) return (Texture2D){ 0 };
    Image image = GenImageColor(256, 64, (Color){ 20, 33, 45, 255 });
    ImageDrawText(&image, label, 8, 18, 30, (Color){ 237, 204, 128, 255 });
    ImageFlipHorizontal(&image);
    Texture2D texture = LoadTextureFromImage(image);
    GenTextureMipmaps(&texture);
    SetTextureFilter(texture, TEXTURE_FILTER_TRILINEAR);
    UnloadImage(image);
    return texture;
}

static Model BuildFixedSign(const WorldBuilding *building, Texture2D texture)
{
    const float width = building->kind == BUILDING_SKETCHY_DEALER ? 6.0f : 5.2f;
    const float height = building->kind == BUILDING_SKETCHY_DEALER ? 1.5f : 1.2f;
    const float centerX = (float)building->originX + building->size / 2.0f;
    const float centerZ = (float)building->originZ + building->size / 2.0f;
    const float centerY = (float)building->baseHeight + 3.25f;
    float vertices[12];
    float normals[12] = { 0 };
    const float texcoords[8] = { 0, 1, 1, 1, 1, 0, 0, 0 };
    unsigned short indices[6] = { 0, 1, 2, 0, 2, 3 };
    const float halfWidth = width * 0.5f;
    const float halfHeight = height * 0.5f;
    float normal[3];

    switch (building->doorSide) {
        case 0:
            vertices[0] = centerX - halfWidth; vertices[1] = centerY - halfHeight; vertices[2] = (float)building->originZ - 0.08f;
            vertices[3] = centerX + halfWidth; vertices[4] = centerY - halfHeight; vertices[5] = (float)building->originZ - 0.08f;
            vertices[6] = centerX + halfWidth; vertices[7] = centerY + halfHeight; vertices[8] = (float)building->originZ - 0.08f;
            vertices[9] = centerX - halfWidth; vertices[10] = centerY + halfHeight; vertices[11] = (float)building->originZ - 0.08f;
            normal[0] = 0.0f; normal[1] = 0.0f; normal[2] = -1.0f;
            indices[1] = 2; indices[2] = 1; indices[4] = 3; indices[5] = 2;
            break;
        case 1:
            vertices[0] = centerX - halfWidth; vertices[1] = centerY - halfHeight; vertices[2] = (float)(building->originZ + building->size) + 0.08f;
            vertices[3] = centerX + halfWidth; vertices[4] = centerY - halfHeight; vertices[5] = (float)(building->originZ + building->size) + 0.08f;
            vertices[6] = centerX + halfWidth; vertices[7] = centerY + halfHeight; vertices[8] = (float)(building->originZ + building->size) + 0.08f;
            vertices[9] = centerX - halfWidth; vertices[10] = centerY + halfHeight; vertices[11] = (float)(building->originZ + building->size) + 0.08f;
            normal[0] = 0.0f; normal[1] = 0.0f; normal[2] = 1.0f;
            break;
        case 2:
            vertices[0] = (float)building->originX - 0.08f; vertices[1] = centerY - halfHeight; vertices[2] = centerZ + halfWidth;
            vertices[3] = (float)building->originX - 0.08f; vertices[4] = centerY - halfHeight; vertices[5] = centerZ - halfWidth;
            vertices[6] = (float)building->originX - 0.08f; vertices[7] = centerY + halfHeight; vertices[8] = centerZ - halfWidth;
            vertices[9] = (float)building->originX - 0.08f; vertices[10] = centerY + halfHeight; vertices[11] = centerZ + halfWidth;
            normal[0] = -1.0f; normal[1] = 0.0f; normal[2] = 0.0f;
            indices[1] = 2; indices[2] = 1; indices[4] = 3; indices[5] = 2;
            break;
        default:
            vertices[0] = (float)(building->originX + building->size) + 0.08f; vertices[1] = centerY - halfHeight; vertices[2] = centerZ + halfWidth;
            vertices[3] = (float)(building->originX + building->size) + 0.08f; vertices[4] = centerY - halfHeight; vertices[5] = centerZ - halfWidth;
            vertices[6] = (float)(building->originX + building->size) + 0.08f; vertices[7] = centerY + halfHeight; vertices[8] = centerZ - halfWidth;
            vertices[9] = (float)(building->originX + building->size) + 0.08f; vertices[10] = centerY + halfHeight; vertices[11] = centerZ + halfWidth;
            normal[0] = 1.0f; normal[1] = 0.0f; normal[2] = 0.0f;
            break;
    }
    for (int vertex = 0; vertex < 4; vertex++) {
        memcpy(&normals[vertex * 3], normal, sizeof(normal));
    }

    Mesh mesh = { 0 };
    mesh.vertexCount = 4;
    mesh.triangleCount = 2;
    mesh.vertices = malloc(sizeof(vertices));
    mesh.texcoords = malloc(sizeof(texcoords));
    mesh.normals = malloc(sizeof(normals));
    mesh.indices = malloc(sizeof(indices));
    if (mesh.vertices == NULL || mesh.texcoords == NULL || mesh.normals == NULL ||
        mesh.indices == NULL) {
        free(mesh.vertices);
        free(mesh.texcoords);
        free(mesh.normals);
        free(mesh.indices);
        return (Model){ 0 };
    }
    memcpy(mesh.vertices, vertices, sizeof(vertices));
    memcpy(mesh.texcoords, texcoords, sizeof(texcoords));
    memcpy(mesh.normals, normals, sizeof(normals));
    memcpy(mesh.indices, indices, sizeof(indices));
    UploadMesh(&mesh, false);
    Model model = LoadModelFromMesh(mesh);
    if (model.meshCount > 0) {
        SetMaterialTexture(&model.materials[0], MATERIAL_MAP_DIFFUSE, texture);
    }
    return model;
}

bool WorldRendererBuild(WorldRenderer *renderer, const World *world, int quality)
{
    if (renderer == NULL || world == NULL) return false;
    WorldRendererUnload(renderer);
    renderer->quality = quality < 0 || quality > 2 ? 0 : quality;

    renderer->models = calloc(RENDER_REGION_COUNT, sizeof(*renderer->models));
    renderer->modelCounts = calloc(RENDER_REGION_COUNT,
                                   sizeof(*renderer->modelCounts));
    const size_t interiorCount = (size_t)WORLD_MAX_BUILDINGS *
                                 BLOCK_TYPE_COUNT * MAX_REGION_MESHES;
    renderer->interiorModels = calloc(interiorCount,
                                      sizeof(*renderer->interiorModels));
    renderer->interiorModelCounts = calloc(
        (size_t)WORLD_MAX_BUILDINGS * BLOCK_TYPE_COUNT,
        sizeof(*renderer->interiorModelCounts));
    FaceBuilder (*builders)[BLOCK_TYPE_COUNT] = calloc(
        RENDER_REGION_COUNT, sizeof(*builders));
    FaceBuilder (*interiorBuilders)[BLOCK_TYPE_COUNT] = calloc(
        WORLD_MAX_BUILDINGS, sizeof(*interiorBuilders));
    if (renderer->models == NULL || renderer->modelCounts == NULL ||
        renderer->interiorModels == NULL ||
        renderer->interiorModelCounts == NULL || builders == NULL ||
        interiorBuilders == NULL) {
        free(builders);
        free(interiorBuilders);
        WorldRendererUnload(renderer);
        return false;
    }

    if (!BuildBlockFaces(builders, interiorBuilders, renderer, world)) {
        FreeBuilders(builders, RENDER_REGION_COUNT);
        FreeBuilders(interiorBuilders, WORLD_MAX_BUILDINGS);
        free(builders);
        free(interiorBuilders);
        WorldRendererUnload(renderer);
        return false;
    }
    if (!CollectRenderProps(renderer, world)) {
        FreeBuilders(builders, RENDER_REGION_COUNT);
        FreeBuilders(interiorBuilders, WORLD_MAX_BUILDINGS);
        free(builders);
        free(interiorBuilders);
        WorldRendererUnload(renderer);
        return false;
    }

    for (int region = 0; region < RENDER_REGION_COUNT; region++) {
        for (int type = BLOCK_GRASS; type < BLOCK_TYPE_COUNT; type++) {
            if (!FlushFaceBuilder(renderer, region, (BlockType)type,
                                  &builders[region][type])) {
                FreeBuilders(builders, RENDER_REGION_COUNT);
                FreeBuilders(interiorBuilders, WORLD_MAX_BUILDINGS);
                free(builders);
                free(interiorBuilders);
                WorldRendererUnload(renderer);
                return false;
            }
        }
    }
    for (int building = 0; building < world->buildingCount; building++) {
        for (int type = BLOCK_GRASS; type < BLOCK_TYPE_COUNT; type++) {
            if (!FlushInteriorFaceBuilder(renderer, building, (BlockType)type,
                                          &interiorBuilders[building][type])) {
                FreeBuilders(builders, RENDER_REGION_COUNT);
                FreeBuilders(interiorBuilders, WORLD_MAX_BUILDINGS);
                free(builders);
                free(interiorBuilders);
                WorldRendererUnload(renderer);
                return false;
            }
        }
    }

    for (int index = 0; index < world->buildingCount; index++) {
        renderer->signTextures[index] =
            LoadStoreSign(world->buildings[index].kind);
        if (renderer->signTextures[index].id != 0) {
            renderer->signModels[index] =
                BuildFixedSign(&world->buildings[index],
                               renderer->signTextures[index]);
        }
    }

    FreeBuilders(builders, RENDER_REGION_COUNT);
    FreeBuilders(interiorBuilders, WORLD_MAX_BUILDINGS);
    free(builders);
    free(interiorBuilders);
    return true;
}

static Vector3 NormalizeVector(Vector3 value)
{
    const float length = sqrtf(value.x * value.x + value.y * value.y +
                               value.z * value.z);
    if (length <= 0.0001f) return (Vector3){ 0.0f, 0.0f, 1.0f };
    return (Vector3){ value.x / length, value.y / length, value.z / length };
}

static float DotVector(Vector3 first, Vector3 second)
{
    return first.x * second.x + first.y * second.y + first.z * second.z;
}

static bool RegionVisible(const Camera3D *camera, int regionX, int regionZ)
{
    const Vector3 forward = NormalizeVector((Vector3){
        camera->target.x - camera->position.x,
        camera->target.y - camera->position.y,
        camera->target.z - camera->position.z
    });
    const Vector3 right = NormalizeVector((Vector3){
        camera->up.y * forward.z - camera->up.z * forward.y,
        camera->up.z * forward.x - camera->up.x * forward.z,
        camera->up.x * forward.y - camera->up.y * forward.x
    });
    const Vector3 up = NormalizeVector((Vector3){
        forward.y * right.z - forward.z * right.y,
        forward.z * right.x - forward.x * right.z,
        forward.x * right.y - forward.y * right.x
    });
    const float tanVertical = tanf(camera->fovy * PI / 360.0f);
    const float aspect = (float)GetScreenWidth() / (float)GetScreenHeight();
    const float tanHorizontal = tanVertical * aspect;
    const Vector3 planes[6] = {
        { forward.x * tanHorizontal + right.x,
          forward.y * tanHorizontal + right.y,
          forward.z * tanHorizontal + right.z },
        { forward.x * tanHorizontal - right.x,
          forward.y * tanHorizontal - right.y,
          forward.z * tanHorizontal - right.z },
        { forward.x * tanVertical - up.x,
          forward.y * tanVertical - up.y,
          forward.z * tanVertical - up.z },
        { forward.x * tanVertical + up.x,
          forward.y * tanVertical + up.y,
          forward.z * tanVertical + up.z },
        forward,
        forward
    };
    const Vector3 center = {
        (float)(regionX * RENDER_REGION_SIZE) + RENDER_REGION_SIZE * 0.5f,
        WORLD_HEIGHT * 0.5f,
        (float)(regionZ * RENDER_REGION_SIZE) + RENDER_REGION_SIZE * 0.5f
    };
    const Vector3 delta = { center.x - camera->position.x,
                            center.y - camera->position.y,
                            center.z - camera->position.z };
    const float halfX = RENDER_REGION_SIZE * 0.5f;
    const float halfY = WORLD_HEIGHT * 0.5f;
    const float halfZ = RENDER_REGION_SIZE * 0.5f;

    for (int plane = 0; plane < 6; plane++) {
        const Vector3 normal = planes[plane];
        const float radius = fabsf(normal.x) * halfX +
                             fabsf(normal.y) * halfY +
                             fabsf(normal.z) * halfZ;
        const float distance = DotVector(normal, delta);
        if (plane == 4 && distance + radius < 1.0f) return false;
        if (plane == 5 && distance - radius > 320.0f) return false;
        if (plane < 4 && distance + radius < 0.0f) return false;
    }
    return true;
}

static bool PlayerInsideBuilding(const WorldBuilding *building,
                                 const Vector3 *position)
{
    const int roofY = building->baseHeight + building->stories * 4;
    return position->x > building->originX &&
           position->x < building->originX + building->size - 1 &&
           position->z > building->originZ &&
           position->z < building->originZ + building->size - 1 &&
           position->y >= building->baseHeight &&
           position->y <= roofY;
}

static void DrawInteriorStairs(const World *world,
                               const WorldBuilding *building, int quality)
{
    const int roofY = building->baseHeight + building->stories * 4;
    const Color tread = quality == 0 ? (Color){ 133, 136, 139, 255 } :
                                       (Color){ 126, 118, 103, 255 };
    const Color rail = (Color){ 95, 106, 115, 255 };
    for (int y = building->baseHeight + 1; y <= roofY; y++) {
        for (int z = building->originZ + 1;
             z < building->originZ + building->size - 1; z++) {
            for (int x = building->originX + 1;
                 x < building->originX + building->size - 1; x++) {
                if (WorldGetBlock(world, x, y, z) != BLOCK_STAIRS) continue;
                DrawCubeV((Vector3){ (float)x + 0.5f, (float)y + 0.9f,
                                     (float)z + 0.5f },
                          (Vector3){ 1.0f, 0.18f, 1.0f }, tread);
                DrawCubeV((Vector3){ (float)x + 0.9f, (float)y + 0.45f,
                                     (float)z + 0.5f },
                          (Vector3){ 0.18f, 0.9f, 1.0f }, tread);
                DrawCubeV((Vector3){ (float)x + 0.5f, (float)y + 1.3f,
                                     (float)z + 0.08f },
                          (Vector3){ 1.0f, 0.08f, 0.08f }, rail);
                DrawCubeV((Vector3){ (float)x + 0.5f, (float)y + 1.3f,
                                     (float)z + 0.92f },
                          (Vector3){ 1.0f, 0.08f, 0.08f }, rail);
            }
        }
    }
}

static int PropBuildingIndex(const World *world, const RenderProp *prop)
{
    for (int index = 0; index < world->buildingCount; index++) {
        const WorldBuilding *building = &world->buildings[index];
        const int roofY = building->baseHeight + building->stories * 4;
        if (prop->x > building->originX &&
            prop->x < building->originX + building->size - 1 &&
            prop->z > building->originZ &&
            prop->z < building->originZ + building->size - 1 &&
            prop->y >= building->baseHeight && prop->y < roofY) {
            return index;
        }
    }
    return -1;
}

static void DrawRenderProp(const RenderProp *prop)
{
    const Vector3 center = { (float)prop->x + 0.5f,
                             (float)prop->y + 0.5f,
                             (float)prop->z + 0.5f };
    switch (prop->type) {
        case BLOCK_BED:
            DrawCube((Vector3){ center.x, (float)prop->y + 0.22f, center.z },
                     1.0f, 0.36f, 1.0f, (Color){ 106, 73, 49, 255 });
            DrawCube((Vector3){ center.x, (float)prop->y + 0.53f, center.z },
                     0.94f, 0.34f, 0.94f, (Color){ 185, 196, 205, 255 });
            DrawCube((Vector3){ center.x, (float)prop->y + 0.77f,
                                (float)prop->z + 0.23f },
                     0.55f, 0.16f, 0.34f, (Color){ 225, 225, 213, 255 });
            DrawCube((Vector3){ center.x, (float)prop->y + 0.54f,
                                (float)prop->z + 0.06f },
                     1.0f, 0.85f, 0.12f, (Color){ 106, 73, 49, 255 });
            break;
        case BLOCK_TREE:
            DrawCube((Vector3){ center.x, (float)prop->y + 0.5f, center.z },
                     0.28f, 1.0f, 0.28f, (Color){ 112, 81, 57, 255 });
            break;
        case BLOCK_LEAF:
            DrawCube(center, 1.08f, 1.08f, 1.08f,
                     (Color){ 76, 131, 76, 255 });
            break;
        case BLOCK_BENCH:
            DrawCube((Vector3){ center.x, (float)prop->y + 0.72f, center.z },
                     1.0f, 0.16f, 0.88f, (Color){ 126, 79, 45, 255 });
            DrawCube((Vector3){ center.x, (float)prop->y + 0.48f,
                                (float)prop->z + 0.08f },
                     1.0f, 0.16f, 0.12f, (Color){ 126, 79, 45, 255 });
            for (int side = -1; side <= 1; side += 2) {
                DrawCube((Vector3){ center.x + (float)side * 0.36f,
                                    (float)prop->y + 0.3f, center.z },
                         0.12f, 0.6f, 0.72f, (Color){ 68, 71, 74, 255 });
            }
            break;
        case BLOCK_REGISTER:
            DrawCube((Vector3){ center.x, (float)prop->y + 0.48f, center.z },
                     0.9f, 0.96f, 0.82f, (Color){ 61, 65, 68, 255 });
            DrawCube((Vector3){ center.x, (float)prop->y + 0.9f,
                                (float)prop->z + 0.12f },
                     0.34f, 0.16f, 0.25f, (Color){ 35, 40, 45, 255 });
            DrawCube((Vector3){ center.x, (float)prop->y + 0.91f,
                                (float)prop->z + 0.105f },
                     0.25f, 0.1f, 0.03f, (Color){ 82, 187, 157, 255 });
            break;
        case BLOCK_FURNITURE:
            DrawCube((Vector3){ center.x, (float)prop->y + 0.92f, center.z },
                     0.92f, 0.16f, 0.82f, (Color){ 123, 80, 52, 255 });
            for (int side = -1; side <= 1; side += 2) {
                for (int end = -1; end <= 1; end += 2) {
                    DrawCube((Vector3){ center.x + (float)side * 0.34f,
                                        (float)prop->y + 0.42f,
                                        center.z + (float)end * 0.3f },
                             0.09f, 0.84f, 0.09f, (Color){ 95, 62, 41, 255 });
                }
            }
            break;
        case BLOCK_ELEVATOR:
            DrawCube((Vector3){ center.x - 0.43f, center.y, center.z },
                     0.12f, 1.0f, 1.0f, (Color){ 101, 125, 139, 255 });
            DrawCube((Vector3){ center.x + 0.43f, center.y, center.z },
                     0.12f, 1.0f, 1.0f, (Color){ 101, 125, 139, 255 });
            DrawCube((Vector3){ center.x, center.y + 0.45f, center.z },
                     0.85f, 0.1f, 1.0f, (Color){ 101, 125, 139, 255 });
            DrawCube((Vector3){ center.x, center.y - 0.45f, center.z },
                     0.85f, 0.1f, 1.0f, (Color){ 101, 125, 139, 255 });
            DrawCube((Vector3){ center.x, center.y, center.z + 0.44f },
                     0.8f, 0.9f, 0.12f, (Color){ 71, 91, 104, 255 });
            break;
        default:
            break;
    }
}

static void DrawShopDetails(const World *world)
{
    for (int index = 0; index < world->buildingCount; index++) {
        const WorldBuilding *building = &world->buildings[index];
        if (building->kind != BUILDING_FOOD_SHOP &&
            building->kind != BUILDING_VEHICLE_DEALERSHIP &&
            building->kind != BUILDING_WEAPON_SHOP &&
            building->kind != BUILDING_GENERAL_STORE &&
            building->kind != BUILDING_SKETCHY_DEALER) continue;
        const float centerX = (float)building->originX + building->size * 0.5f;
        const float centerZ = (float)building->originZ + building->size * 0.5f;
        Color awning = (Color){ 199, 61, 54, 255 };
        if (building->kind == BUILDING_VEHICLE_DEALERSHIP) {
            awning = (Color){ 52, 112, 174, 255 };
        } else if (building->kind == BUILDING_WEAPON_SHOP) {
            awning = (Color){ 74, 126, 79, 255 };
        } else if (building->kind == BUILDING_GENERAL_STORE) {
            awning = (Color){ 222, 164, 58, 255 };
        } else if (building->kind == BUILDING_SKETCHY_DEALER) {
            awning = (Color){ 134, 74, 159, 255 };
        }
        const float y = (float)building->baseHeight + 2.9f;
        if (building->doorSide == 0 || building->doorSide == 1) {
            const float z = building->doorSide == 0 ?
                (float)building->originZ - 0.55f :
                (float)(building->originZ + building->size) + 0.55f;
            DrawCube((Vector3){ centerX, y, z }, 5.0f, 0.16f, 1.1f, awning);
            DrawCube((Vector3){ centerX - 1.5f, y - 0.12f, z },
                     0.12f, 0.2f, 1.1f, WHITE);
            DrawCube((Vector3){ centerX + 1.5f, y - 0.12f, z },
                     0.12f, 0.2f, 1.1f, WHITE);
        } else {
            const float x = building->doorSide == 2 ?
                (float)building->originX - 0.55f :
                (float)(building->originX + building->size) + 0.55f;
            DrawCube((Vector3){ x, y, centerZ }, 1.1f, 0.16f, 5.0f, awning);
            DrawCube((Vector3){ x, y - 0.12f, centerZ - 1.5f },
                     1.1f, 0.2f, 0.12f, WHITE);
            DrawCube((Vector3){ x, y - 0.12f, centerZ + 1.5f },
                     1.1f, 0.2f, 0.12f, WHITE);
        }
    }
}

static int DoorPanelHeight(const World *world, int x, int y, int z,
                           int maxHeight)
{
    int height = 0;
    while (height < maxHeight && y + height < WORLD_HEIGHT &&
           WorldGetBlock(world, x, y + height, z) == BLOCK_DOOR) {
        height++;
    }
    return height;
}

static void DrawSlidingDoor(WorldRenderer *renderer, const World *world,
                            int buildingIndex, int doorSlot, int x, int z,
                            int baseY, int panelHeight, bool horizontal,
                            bool roofDoor)
{
    if (panelHeight <= 0) return;
    const float target = WorldIsDoorClosed(world, x, z) ? 0.0f : 1.0f;
    float *amount = &renderer->doorOpenAmount[buildingIndex][doorSlot];
    const float step = fminf(1.0f, GetFrameTime() * 4.5f);
    *amount += (target - *amount) * step;
    if (fabsf(target - *amount) < 0.005f) *amount = target;

    const float slide = *amount * 0.88f;
    Vector3 center = { (float)x + 0.5f, (float)baseY +
                       (float)panelHeight * 0.5f, (float)z + 0.5f };
    if (horizontal) center.x += slide;
    else center.z += slide;
    const Color material = roofDoor ? (Color){ 92, 113, 127, 255 } :
                                       (Color){ 112, 76, 47, 255 };
    const Vector3 dimensions = horizontal ?
        (Vector3){ 0.92f, (float)panelHeight, 0.12f } :
        (Vector3){ 0.12f, (float)panelHeight, 0.92f };
    DrawCubeV(center, dimensions, material);

    const float handleOffset = 0.31f;
    Vector3 handle = center;
    if (horizontal) {
        handle.x += handleOffset;
        handle.z += 0.08f;
        DrawCube(handle, 0.07f, 0.18f, 0.05f,
                 (Color){ 218, 187, 111, 255 });
    } else {
        handle.z += handleOffset;
        handle.x += 0.08f;
        DrawCube(handle, 0.05f, 0.18f, 0.07f,
                 (Color){ 218, 187, 111, 255 });
    }
}

static void DrawAnimatedDoors(WorldRenderer *renderer, const World *world,
                              const Camera3D *camera)
{
    for (int index = 0; index < world->buildingCount; index++) {
        const WorldBuilding *building = &world->buildings[index];
        const float dx = camera->position.x -
                         ((float)building->originX + building->size * 0.5f);
        const float dz = camera->position.z -
                         ((float)building->originZ + building->size * 0.5f);
        if (dx * dx + dz * dz > 190.0f * 190.0f) continue;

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
        const int mainBaseY = building->baseHeight + 1;
        const int mainHeight = DoorPanelHeight(world, doorX, mainBaseY,
                                               doorZ, 3);
        DrawSlidingDoor(renderer, world, index, 0, doorX, doorZ,
                        mainBaseY, mainHeight,
                        building->doorSide <= 1, false);

        if (building->kind != BUILDING_SKYSCRAPER) continue;
        const int roofY = building->baseHeight + building->stories * 4;
        const int roofDoorX = world->generatorVersion >= 8 ?
                              building->originX + 5 :
                              building->originX + center;
        const int roofDoorZ = world->generatorVersion >= 8 ?
                              building->originZ + 2 :
                              building->originZ + center;
        const int roofBaseY = roofY + 1;
        const int roofHeight = DoorPanelHeight(world, roofDoorX, roofBaseY,
                                               roofDoorZ, 2);
        DrawSlidingDoor(renderer, world, index, 1, roofDoorX, roofDoorZ,
                        roofBaseY, roofHeight, true, true);
    }
}

void WorldRendererDraw(WorldRenderer *renderer, const World *world,
                       const Camera3D *camera, const Vector3 *playerPosition,
                       float lightLevel)
{
    static const Color tints[BLOCK_TYPE_COUNT] = {
        { 0, 0, 0, 0 }, { 155, 205, 132, 255 }, { 188, 151, 110, 255 },
        { 188, 195, 202, 255 }, { 164, 112, 72, 255 },
        { 196, 146, 96, 255 }, { 118, 175, 206, 255 },
        { 180, 125, 92, 255 }, { 65, 68, 72, 255 },
        { 160, 160, 154, 255 }, { 220, 220, 210, 255 },
        { 170, 175, 178, 255 }, { 166, 87, 67, 255 },
        { 112, 145, 172, 255 }, { 112, 76, 47, 255 },
        { 73, 139, 68, 255 }, { 123, 80, 46, 255 },
        { 128, 132, 135, 255 }, { 92, 113, 127, 255 },
        { 120, 84, 61, 255 }, { 55, 59, 62, 255 },
        { 104, 139, 173, 255 }, { 115, 124, 132, 255 },
        { 72, 143, 184, 255 }
    };

    if (renderer == NULL || world == NULL || camera == NULL ||
        playerPosition == NULL || renderer->models == NULL) return;
    if (lightLevel < 0.25f) lightLevel = 0.25f;
    if (lightLevel > 1.0f) lightLevel = 1.0f;

    bool visibleRegions[RENDER_REGION_COUNT] = { false };
    const int regionsX = (WorldGetWidth(world) + RENDER_REGION_SIZE - 1) /
                         RENDER_REGION_SIZE;
    const int regionsZ = (WorldGetDepth(world) + RENDER_REGION_SIZE - 1) /
                         RENDER_REGION_SIZE;
    for (int regionZ = 0; regionZ < regionsZ; regionZ++) {
        for (int regionX = 0; regionX < regionsX; regionX++) {
            const int region = regionZ * RENDER_REGIONS_PER_AXIS + regionX;
            visibleRegions[region] = RegionVisible(camera, regionX, regionZ);
            if (!visibleRegions[region]) continue;
            for (int type = BLOCK_GRASS; type < BLOCK_TYPE_COUNT; type++) {
                if (type == BLOCK_GLASS) continue;
                const Color tint = renderer->quality == 0 ? (Color){
                    (unsigned char)((float)tints[type].r * lightLevel),
                    (unsigned char)((float)tints[type].g * lightLevel),
                    (unsigned char)((float)tints[type].b * lightLevel), 255
                } : (Color){ (unsigned char)(255.0f * lightLevel),
                             (unsigned char)(255.0f * lightLevel),
                             (unsigned char)(255.0f * lightLevel), 255 };
                const Color finalTint = type == BLOCK_WATER ?
                    (Color){ tint.r, tint.g, tint.b, 205 } : tint;
                for (int mesh = 0; mesh < renderer->modelCounts[region][type]; mesh++) {
                    DrawModel(renderer->models[region][type][mesh],
                              (Vector3){ 0.0f, 0.0f, 0.0f }, 1.0f, finalTint);
                }
            }
        }
    }

    for (int index = 0; index < world->buildingCount; index++) {
        if (renderer->signModels[index].meshCount > 0) {
            DrawModel(renderer->signModels[index], (Vector3){ 0.0f, 0.0f, 0.0f },
                      1.0f, WHITE);
        }
        if (renderer->interiorModels == NULL) continue;
        if (PlayerInsideBuilding(&world->buildings[index], playerPosition)) {
            const int first = index * BLOCK_TYPE_COUNT;
            for (int type = BLOCK_GRASS; type < BLOCK_TYPE_COUNT; type++) {
                const int builderIndex = first + type;
                for (int mesh = 0;
                     mesh < renderer->interiorModelCounts[builderIndex]; mesh++) {
                    const int modelIndex = builderIndex * MAX_REGION_MESHES + mesh;
                    const Color tint = renderer->quality == 0 ? (Color){
                        (unsigned char)((float)tints[type].r * lightLevel),
                        (unsigned char)((float)tints[type].g * lightLevel),
                        (unsigned char)((float)tints[type].b * lightLevel), 255
                    } : (Color){ (unsigned char)(255.0f * lightLevel),
                                 (unsigned char)(255.0f * lightLevel),
                                 (unsigned char)(255.0f * lightLevel), 255 };
                    DrawModel(renderer->interiorModels[modelIndex],
                              (Vector3){ 0.0f, 0.0f, 0.0f }, 1.0f, tint);
                }
            }
            DrawInteriorStairs(world, &world->buildings[index], renderer->quality);
        }
    }

    DrawAnimatedDoors(renderer, world, camera);

    for (size_t propIndex = 0; propIndex < renderer->propCount; propIndex++) {
        const RenderProp *prop = &renderer->props[propIndex];
        const float dx = camera->position.x - (float)prop->x;
        const float dz = camera->position.z - (float)prop->z;
        if (dx * dx + dz * dz > 190.0f * 190.0f) continue;
        const int buildingIndex = PropBuildingIndex(world, prop);
        if (buildingIndex >= 0 &&
            !PlayerInsideBuilding(&world->buildings[buildingIndex],
                                  playerPosition)) continue;
        DrawRenderProp(prop);
    }
    DrawShopDetails(world);

    if (world->generatorVersion >= 4) {
        static const Color carColors[] = {
            { 188, 42, 45, 255 }, { 42, 94, 162, 255 }, { 203, 181, 66, 255 },
            { 68, 137, 83, 255 }, { 180, 180, 176, 255 }
        };
        for (int index = 0; index < WorldGetPedestrianCount(world); index++) {
            const WorldPedestrian *pedestrian = &world->pedestrians[index];
            const float dx = camera->position.x - pedestrian->x;
            const float dz = camera->position.z - pedestrian->z;
            if (dx * dx + dz * dz > 150.0f * 150.0f) continue;
            const float y = (float)WorldGetSurfaceHeight(world,
                (int)pedestrian->x, (int)pedestrian->z) + 1.0f;
            if (pedestrian->downTimer > 0.0f) {
                DrawCube((Vector3){ pedestrian->x, y + 0.18f, pedestrian->z },
                         0.72f, 0.32f, 0.4f, (Color){ 174, 85, 67, 255 });
                continue;
            }
            const Color shirt = index % 2 == 0 ? (Color){ 53, 105, 163, 255 } :
                                                 (Color){ 174, 85, 67, 255 };
            const float stride = sinf((float)GetTime() * pedestrian->speed * 7.0f +
                                      pedestrian->progress) * 0.16f;
            DrawCube((Vector3){ pedestrian->x, y + 1.0f, pedestrian->z },
                     0.45f, 0.72f, 0.34f, shirt);
            DrawSphere((Vector3){ pedestrian->x, y + 1.58f, pedestrian->z },
                       0.22f, (Color){ 212, 175, 143, 255 });
            for (int side = -1; side <= 1; side += 2) {
                DrawCube((Vector3){ pedestrian->x + (float)side * 0.15f,
                                    y + 0.4f + stride, pedestrian->z },
                         0.15f, 0.55f, 0.17f, (Color){ 42, 48, 58, 255 });
                DrawCube((Vector3){ pedestrian->x + (float)side * 0.3f,
                                    y + 1.0f + stride * (float)side,
                                    pedestrian->z },
                         0.14f, 0.58f, 0.16f, shirt);
            }
        }
        for (int index = 0; index < WorldGetTrafficCount(world); index++) {
            const WorldTrafficCar *car = &world->traffic[index];
            const float dx = camera->position.x - car->x;
            const float dz = camera->position.z - car->z;
            if (dx * dx + dz * dz > 190.0f * 190.0f) continue;
            const float ground = (float)WorldGetSurfaceHeight(world,
                (int)car->x, (int)car->z) + 1.0f;
            const Color color = carColors[car->color % 5u];
            const Vector3 body = { car->x, ground + 0.45f, car->z };
            const Vector3 cabin = { car->x, ground + 0.93f, car->z };
            DrawCube(body, car->horizontal ? 4.2f : 2.2f, 1.45f,
                     car->horizontal ? 2.2f : 4.2f, color);
            DrawCube(cabin, car->horizontal ? 2.4f : 1.45f, 0.95f,
                     car->horizontal ? 1.45f : 2.4f, (Color){ 165, 201, 213, 255 });
            const Vector3 bumper = {
                car->x + (car->horizontal ? 2.08f : 0.0f),
                ground + 0.35f,
                car->z + (car->horizontal ? 0.0f : 2.08f)
            };
            DrawCube(bumper, car->horizontal ? 0.22f : 1.9f, 0.28f,
                     car->horizontal ? 1.9f : 0.22f,
                     (Color){ 54, 57, 60, 255 });
            for (int side = -1; side <= 1; side += 2) {
                DrawCube((Vector3){
                    car->x + (car->horizontal ? 2.13f : (float)side * 0.65f),
                    ground + 0.78f,
                    car->z + (car->horizontal ? (float)side * 0.65f : 2.13f)
                }, car->horizontal ? 0.08f : 0.3f, 0.18f,
                   car->horizontal ? 0.3f : 0.08f,
                   (Color){ 247, 225, 148, 255 });
            }
            for (int side = -1; side <= 1; side += 2) {
                for (int end = -1; end <= 1; end += 2) {
                    const Vector3 wheel = {
                        car->x + (car->horizontal ? (float)end * 1.25f : (float)side * 0.92f),
                        ground + 0.28f,
                        car->z + (car->horizontal ? (float)side * 0.92f : (float)end * 1.25f)
                    };
                    DrawCube(wheel, car->horizontal ? 0.56f : 0.38f, 0.55f,
                             car->horizontal ? 0.38f : 0.56f,
                             (Color){ 35, 38, 42, 255 });
                }

            }
        }
        if (world->dealerArrived) {
            const float dx = camera->position.x - world->dealerMeetX;
            const float dz = camera->position.z - world->dealerMeetZ;
            if (dx * dx + dz * dz < 180.0f * 180.0f) {
                const int dealerX = (int)floorf(world->dealerMeetX);
                const int dealerZ = (int)floorf(world->dealerMeetZ);
                const float floor = (float)WorldGetSurfaceHeight(
                    world, dealerX, dealerZ) + 1.0f;
                DrawCube((Vector3){ world->dealerMeetX, floor + 1.0f,
                                    world->dealerMeetZ },
                         0.62f, 0.88f, 0.45f,
                         (Color){ 112, 67, 133, 255 });
                DrawSphere((Vector3){ world->dealerMeetX, floor + 1.68f,
                                      world->dealerMeetZ },
                           0.24f, (Color){ 188, 145, 118, 255 });
                DrawCube((Vector3){ world->dealerMeetX, floor + 0.32f,
                                    world->dealerMeetZ },
                         0.38f, 0.55f, 0.34f, (Color){ 37, 39, 43, 255 });
            }
        }
        for (int index = 0; index < world->buildingCount; index++) {
            const WorldBuilding *building = &world->buildings[index];
            if (building->kind != BUILDING_SCHOOL) continue;
            const float teacherX = (float)building->originX + building->size / 2.0f;
            const float teacherZ = (float)building->originZ + 3.0f;
            const float dx = camera->position.x - teacherX;
            const float dz = camera->position.z - teacherZ;
            if (dx * dx + dz * dz > 90.0f * 90.0f) continue;
            const float floor = (float)building->baseHeight + 1.0f;
            const float turn = WorldTeacherIsLooking(world) ? 0.0f : 0.3f;
            DrawCube((Vector3){ teacherX, floor + 0.85f, teacherZ },
                     0.58f, 0.9f, 0.42f, (Color){ 69, 92, 130, 255 });
            DrawSphere((Vector3){ teacherX + turn, floor + 1.5f, teacherZ },
                       0.24f, (Color){ 205, 166, 132, 255 });
        }

        if (world->policeActive && world->policeResponseTimer <= 0.0f) {
            const float ground = (float)WorldGetSurfaceHeight(world,
                (int)world->policeX, (int)world->policeZ) + 1.0f;
            DrawCube((Vector3){ world->policeX, ground + 0.85f, world->policeZ },
                     4.4f, 1.55f, 2.25f, (Color){ 24, 45, 104, 255 });
            DrawCube((Vector3){ world->policeX, ground + 1.65f, world->policeZ },
                     2.4f, 0.7f, 1.35f, (Color){ 120, 156, 177, 255 });
            const Color flash = ((int)(GetTime() * 8.0) % 2) == 0 ?
                                (Color){ 225, 28, 38, 255 } :
                                (Color){ 35, 88, 225, 255 };
            DrawCube((Vector3){ world->policeX, ground + 2.05f, world->policeZ },
                     0.8f, 0.24f, 0.28f, flash);
            const float dx = camera->position.x - world->policeX;
            const float dy = camera->position.y - ground;
            const float dz = camera->position.z - world->policeZ;
            if (dx * dx + dy * dy + dz * dz < 144.0f) {
                DrawCube((Vector3){ world->policeX + 2.5f, ground + 0.9f,
                                    world->policeZ }, 0.45f, 0.95f, 0.4f,
                         (Color){ 27, 44, 82, 255 });
            }
        }
    }

    BeginBlendMode(BLEND_ALPHA);
    const unsigned char alpha = renderer->quality == 0 ? 112 : 145;
    const Color glassTint = { 190, 225, 238, alpha };
    for (int regionZ = 0; regionZ < regionsZ; regionZ++) {
        for (int regionX = 0; regionX < regionsX; regionX++) {
            const int region = regionZ * RENDER_REGIONS_PER_AXIS + regionX;
            if (!visibleRegions[region]) continue;
            for (int mesh = 0;
                 mesh < renderer->modelCounts[region][BLOCK_GLASS]; mesh++) {
                DrawModel(renderer->models[region][BLOCK_GLASS][mesh],
                          (Vector3){ 0.0f, 0.0f, 0.0f }, 1.0f, glassTint);
            }
        }
    }
    EndBlendMode();
}

void WorldRendererUnload(WorldRenderer *renderer)
{
    if (renderer == NULL) return;

    if (renderer->models != NULL && renderer->modelCounts != NULL) {
        for (int region = 0; region < RENDER_REGION_COUNT; region++) {
            for (int type = BLOCK_GRASS; type < BLOCK_TYPE_COUNT; type++) {
                for (int mesh = 0;
                     mesh < renderer->modelCounts[region][type]; mesh++) {
                    UnloadModel(renderer->models[region][type][mesh]);
                }
            }
        }
    }
    if (renderer->interiorModels != NULL &&
        renderer->interiorModelCounts != NULL) {
        const int builderCount = WORLD_MAX_BUILDINGS * BLOCK_TYPE_COUNT;
        for (int builder = 0; builder < builderCount; builder++) {
            for (int mesh = 0;
                 mesh < renderer->interiorModelCounts[builder]; mesh++) {
                UnloadModel(renderer->interiorModels[
                    builder * MAX_REGION_MESHES + mesh]);
            }
        }
    }
    for (int index = 0; index < WORLD_MAX_BUILDINGS; index++) {
        if (renderer->signModels[index].meshCount > 0) {
            UnloadModel(renderer->signModels[index]);
            renderer->signModels[index] = (Model){ 0 };
        }
        if (renderer->signTextures[index].id != 0) {
            UnloadTexture(renderer->signTextures[index]);
            renderer->signTextures[index] = (Texture2D){ 0 };
        }
    }
    for (int type = BLOCK_GRASS; type < BLOCK_TYPE_COUNT; type++) {
        if (renderer->textures[type].id != 0) {
            UnloadTexture(renderer->textures[type]);
            renderer->textures[type] = (Texture2D){ 0 };
        }
    }
    free(renderer->models);
    free(renderer->modelCounts);
    free(renderer->interiorModels);
    free(renderer->interiorModelCounts);
    free(renderer->props);
    renderer->models = NULL;
    renderer->modelCounts = NULL;
    renderer->interiorModels = NULL;
    renderer->interiorModelCounts = NULL;
    renderer->props = NULL;
    renderer->propCount = 0;
    memset(renderer->doorOpenAmount, 0, sizeof(renderer->doorOpenAmount));
    renderer->quality = 0;
}
