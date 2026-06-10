#version 450

 layout(binding = 4) uniform sampler2D spriteAtlas;

layout(location = 0) in vec2 fragmentUv;
layout(location = 1) in float damageFlash;
layout(location = 0) out vec4 outColor;

void main() {
    vec4 sampleColor = texture(spriteAtlas, fragmentUv);
    if (sampleColor.a < 0.1) {
        discard;
    }

    sampleColor.rgb = mix(sampleColor.rgb, vec3(1.0, 0.35, 0.35), damageFlash * 0.8);
    outColor = sampleColor;
}
