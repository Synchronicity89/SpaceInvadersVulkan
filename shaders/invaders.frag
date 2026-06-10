#version 450

layout(location = 0) out vec4 outColor;

void main() {
    vec2 point = gl_PointCoord - vec2(0.5);
    float distanceSquared = dot(point, point);

    if (distanceSquared > 0.25) {
        discard;
    }

    outColor = vec4(0.45, 0.95, 0.35, 1.0);
}