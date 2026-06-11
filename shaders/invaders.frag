#version 450

layout(binding = 4) uniform sampler2D spriteAtlas;

layout(push_constant) uniform RenderData {
    float screenWidth;
    float screenHeight;
    uint entityKind;
    uint entityCount;
    uint overlayMode;
    uvec3 reserved;
} renderData;

layout(location = 0) in vec2 fragmentUv;
layout(location = 1) in float damageFlash;
layout(location = 0) out vec4 outColor;

const uint OVERLAY_NONE = 0u;
const uint OVERLAY_TITLE = 1u;
const uint OVERLAY_GAME_OVER = 2u;
const uint GLYPH_A = 1u;
const uint GLYPH_E = 2u;
const uint GLYPH_G = 3u;
const uint GLYPH_M = 4u;
const uint GLYPH_O = 5u;
const uint GLYPH_R = 6u;
const uint GLYPH_S = 7u;
const uint GLYPH_T = 8u;
const uint GLYPH_V = 9u;

bool glyphPixel(uint glyph, ivec2 cell) {
    if (cell.x < 0 || cell.x >= 5 || cell.y < 0 || cell.y >= 7) {
        return false;
    }

    uint rowMask = 0u;

    switch (glyph) {
        case GLYPH_A:
            rowMask = uint[7](14u, 17u, 17u, 31u, 17u, 17u, 17u)[cell.y];
            break;
        case GLYPH_E:
            rowMask = uint[7](31u, 16u, 16u, 30u, 16u, 16u, 31u)[cell.y];
            break;
        case GLYPH_G:
            rowMask = uint[7](14u, 17u, 16u, 23u, 17u, 17u, 14u)[cell.y];
            break;
        case GLYPH_M:
            rowMask = uint[7](17u, 27u, 21u, 21u, 17u, 17u, 17u)[cell.y];
            break;
        case GLYPH_O:
            rowMask = uint[7](14u, 17u, 17u, 17u, 17u, 17u, 14u)[cell.y];
            break;
        case GLYPH_R:
            rowMask = uint[7](30u, 17u, 17u, 30u, 20u, 18u, 17u)[cell.y];
            break;
        case GLYPH_S:
            rowMask = uint[7](15u, 16u, 16u, 14u, 1u, 1u, 30u)[cell.y];
            break;
        case GLYPH_T:
            rowMask = uint[7](31u, 4u, 4u, 4u, 4u, 4u, 4u)[cell.y];
            break;
        case GLYPH_V:
            rowMask = uint[7](17u, 17u, 17u, 17u, 17u, 10u, 4u)[cell.y];
            break;
        default:
            return false;
    }

    return ((rowMask >> uint(4 - cell.x)) & 1u) != 0u;
}

float drawWord(vec2 uv, vec2 origin, vec2 size, uint glyphs[9], int glyphCount) {
    vec2 local = (uv - origin) / size;
    int glyphIndex;

    if (local.x < 0.0 || local.x > 1.0 || local.y < 0.0 || local.y > 1.0) {
        return 0.0;
    }

    glyphIndex = int(floor(local.x * float(glyphCount)));
    glyphIndex = clamp(glyphIndex, 0, glyphCount - 1);

    {
        float glyphLocalX = fract(local.x * float(glyphCount));
        ivec2 cell = ivec2(int(floor(glyphLocalX * 5.0)), int(floor(local.y * 7.0)));
        return glyphPixel(glyphs[glyphIndex], cell) ? 1.0 : 0.0;
    }
}

vec4 overlayColor(vec2 uv) {
    vec2 panelMin = vec2(0.18, 0.23);
    vec2 panelMax = vec2(0.82, 0.77);
    bool inPanel = uv.x >= panelMin.x && uv.x <= panelMax.x && uv.y >= panelMin.y && uv.y <= panelMax.y;
    vec4 color = vec4(0.02, 0.03, 0.08, 0.72);

    if (inPanel) {
        color = vec4(0.04, 0.06, 0.12, 0.90);
    }

    if (inPanel) {
        vec2 innerUv = (uv - panelMin) / (panelMax - panelMin);
        float stripe = smoothstep(0.0, 1.0, 0.5 + 0.5 * sin((innerUv.y * 14.0 + innerUv.x * 4.0) * 3.14159));
        color.rgb += vec3(0.02, 0.03, 0.05) * stripe;
    }

    if (renderData.overlayMode == OVERLAY_TITLE) {
        uint glyphs[9] = uint[9](GLYPH_S, GLYPH_T, GLYPH_A, GLYPH_R, GLYPH_T, 0u, 0u, 0u, 0u);
        float ink = drawWord(uv, vec2(0.29, 0.40), vec2(0.42, 0.16), glyphs, 5);
        float bar = smoothstep(0.0, 0.02, 0.02 - abs(uv.y - 0.63)) * smoothstep(0.0, 0.02, uv.x - 0.34) * smoothstep(0.0, 0.02, 0.66 - uv.x);
        color.rgb = mix(color.rgb, vec3(0.92, 0.94, 1.0), ink);
        color.rgb = mix(color.rgb, vec3(0.35, 0.82, 1.0), bar * 0.75);
        return color;
    }

    if (renderData.overlayMode == OVERLAY_GAME_OVER) {
        uint gameGlyphs[9] = uint[9](GLYPH_G, GLYPH_A, GLYPH_M, GLYPH_E, 0u, 0u, 0u, 0u, 0u);
        uint overGlyphs[9] = uint[9](GLYPH_O, GLYPH_V, GLYPH_E, GLYPH_R, 0u, 0u, 0u, 0u, 0u);
        float gameInk = drawWord(uv, vec2(0.31, 0.35), vec2(0.38, 0.13), gameGlyphs, 4);
        float overInk = drawWord(uv, vec2(0.35, 0.52), vec2(0.30, 0.13), overGlyphs, 4);
        color.rgb = mix(color.rgb, vec3(1.0, 0.88, 0.88), gameInk);
        color.rgb = mix(color.rgb, vec3(1.0, 0.44, 0.44), overInk);
        return color;
    }

    return vec4(0.0);
}

void main() {
    if (renderData.overlayMode != OVERLAY_NONE) {
        outColor = overlayColor(fragmentUv);
        return;
    }

    vec4 sampleColor = texture(spriteAtlas, fragmentUv);
    if (sampleColor.a < 0.1) {
        discard;
    }

    sampleColor.rgb = mix(sampleColor.rgb, vec3(1.0, 0.35, 0.35), damageFlash * 0.8);
    outColor = sampleColor;
}
