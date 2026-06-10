#version 450

 layout(binding = 4) uniform sampler2D spriteAtlas;

layout(location = 0) in vec2 fragmentUv;
layout(location = 0) out vec4 outColor;

void main() {
    vec4 sampleColor = texture(spriteAtlas, fragmentUv);
    if (sampleColor.a < 0.1) {
        discard;
    }

    outColor = sampleColor;
}
