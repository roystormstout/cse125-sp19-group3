#version 330 core

uniform mat4 viewProjection;
out vec3 fragPosition;

void main() {
    // A ground-plane strip covering the arena and the camera's outer margin.
    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    fragPosition = vec3(-118.0 + corner.x * 400.0, 0.0, -167.0 + corner.y * 400.0);
    gl_Position = viewProjection * vec4(fragPosition, 1.0);
}
