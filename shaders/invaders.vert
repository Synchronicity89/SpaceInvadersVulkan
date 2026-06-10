#version 450

struct Invader {
    vec2 position;
    vec2 velocity;
    uint alive;
    uint padding;
};

layout(std430, binding = 0) readonly buffer InvaderBuffer {
    Invader invaders[];
};

layout(push_constant) uniform RenderData {
    float screenWidth;
    float screenHeight;
    float pointSize;
    uint invaderCount;
} renderData;

void main() {
    uint id = uint(gl_VertexIndex);

    if (id >= renderData.invaderCount || invaders[id].alive == 0u) {
        gl_Position = vec4(2.0, 2.0, 0.0, 1.0);
        gl_PointSize = 0.0;
        return;
    }

    float x = (invaders[id].position.x / renderData.screenWidth) * 2.0 - 1.0;
    float y = invaders[id].position.y * 2.0 - 1.0;

    gl_Position = vec4(x, y, 0.0, 1.0);
    gl_PointSize = renderData.pointSize;
}
