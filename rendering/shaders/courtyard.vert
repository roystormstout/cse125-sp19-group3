#version 330 core

uniform mat4 viewProjection;
uniform float ambientTime;
uniform bool motes;
out vec3 fragPosition;
out vec2 moteUV;
flat out float moteLight;

void main() {
    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    if (motes) {
        // Offset each slow rise so the lights appear independently, never as a volley.
        float seed = float(gl_InstanceID) + 1.0;
        float angle = seed * 2.39996;
        float phase = fract(seed * .38197 + ambientTime * (.105 + .048 * fract(seed * .73)));
        float radius = 23.0 + 31.0 * fract(seed * .437);
        vec2 pos = vec2(82, 33) + vec2(cos(angle), sin(angle)*.83) * radius;
        pos += vec2(2.5*phase + sin(ambientTime*.81 + seed), .65*cos(seed + ambientTime*.62));
        moteUV = corner * 2.0 - 1.0;
        moteLight = smoothstep(.0, .28, phase) * (1.0-smoothstep(.56, 1.0, phase));
        moteLight *= .72 + .22*sin(seed*3.0 + ambientTime*2.1);
        fragPosition = vec3(pos.x, .65 + phase*4.3, pos.y) + vec3(moteUV.x, 0, moteUV.y) * .86;
        gl_Position = viewProjection * vec4(fragPosition, 1.0);
        return;
    }
    // A ground-plane strip covering the arena and the camera's outer margin.
    fragPosition = vec3(-118.0 + corner.x * 400.0, 0.0, -167.0 + corner.y * 400.0);
    gl_Position = viewProjection * vec4(fragPosition, 1.0);
}
