#version 450

struct Entity {
    vec2 position;
    vec2 velocity;
    vec2 size;
    vec2 aux;
    uint isActive;
    uint spriteIndex;
    uvec2 padding;
};

struct PlayerState {
    Entity entity;
    float cooldown;
    float hitTimer;
    vec2 padding;
};

layout(std430, binding = 0) readonly buffer InvaderBuffer {
    Entity invaders[];
};

layout(std430, binding = 1) readonly buffer BulletBuffer {
    Entity bullets[];
};

layout(std430, binding = 2) readonly buffer PlayerBuffer {
    PlayerState playerState;
};

layout(push_constant) uniform RenderData {
    float screenWidth;
    float screenHeight;
    uint entityKind;
    uint entityCount;
    uint overlayMode;
    uvec3 reserved;
} renderData;

layout(location = 0) out vec2 fragmentUv;
layout(location = 1) out float damageFlash;

const uint ENTITY_INVADER = 0u;
const uint ENTITY_BULLET = 1u;
const uint ENTITY_PLAYER = 2u;
const uint ENTITY_OVERLAY = 3u;

Entity readEntity(uint entityIndex) {
    if (renderData.entityKind == ENTITY_INVADER) {
        return invaders[entityIndex];
    }

    if (renderData.entityKind == ENTITY_BULLET) {
        return bullets[entityIndex];
    }

    return playerState.entity;
}

void main() {
    vec2 quadPositions[6] = vec2[](
        vec2(-0.5, -0.5),
        vec2( 0.5, -0.5),
        vec2( 0.5,  0.5),
        vec2(-0.5, -0.5),
        vec2( 0.5,  0.5),
        vec2(-0.5,  0.5)
    );
    vec2 quadUvs[6] = vec2[](
        vec2(0.0, 1.0),
        vec2(1.0, 1.0),
        vec2(1.0, 0.0),
        vec2(0.0, 1.0),
        vec2(1.0, 0.0),
        vec2(0.0, 0.0)
    );
    uint entityIndex = uint(gl_InstanceIndex);
    uint vertexIndex = uint(gl_VertexIndex) % 6u;
    Entity entity;
    vec2 worldPosition;
    vec2 atlasMin;
    vec2 atlasMax;

    if (renderData.entityKind == ENTITY_OVERLAY) {
        gl_Position = vec4(quadPositions[vertexIndex] * 2.0, 0.0, 1.0);
        fragmentUv = quadPositions[vertexIndex] + vec2(0.5);
        damageFlash = 0.0;
        return;
    }

    if (entityIndex >= renderData.entityCount) {
        gl_Position = vec4(2.0, 2.0, 0.0, 1.0);
        fragmentUv = vec2(0.0);
        damageFlash = 0.0;
        return;
    }

    entity = readEntity(entityIndex);
    if (entity.isActive == 0u) {
        gl_Position = vec4(2.0, 2.0, 0.0, 1.0);
        fragmentUv = vec2(0.0);
        damageFlash = 0.0;
        return;
    }

    damageFlash = renderData.entityKind == ENTITY_PLAYER ? clamp(playerState.hitTimer, 0.0, 1.0) : 0.0;

    worldPosition = entity.position + quadPositions[vertexIndex] * entity.size;
    gl_Position = vec4(
        (worldPosition.x / renderData.screenWidth) * 2.0 - 1.0,
        1.0 - (worldPosition.y / renderData.screenHeight) * 2.0,
        0.0,
        1.0
    );

    atlasMin = vec2(float(entity.spriteIndex) / 3.0, 0.0);
    atlasMax = vec2(float(entity.spriteIndex + 1u) / 3.0, 1.0);
    fragmentUv = mix(atlasMin, atlasMax, quadUvs[vertexIndex]);
}
