#version 330 core

in vec3 fragPosition;
in vec3 fragNormal;
in vec2 texCoord;
out vec4 finalColor;

uniform sampler2D Texture;
uniform vec3 cameraPosition;
uniform vec3 classLight;
uniform bool isEvading;
uniform bool isInvincible;
uniform bool isCharging;
uniform bool isInvisible;
uniform bool silenced;
uniform float castGlow;
uniform bool outlinePass;

void main() {
    if (outlinePass) {
        finalColor = vec4(0.0, 0.0, 0.0, isInvisible ? .48 : 1.0);
        return;
    }
    vec3 n = normalize(fragNormal);
    vec3 eye = normalize(cameraPosition - fragPosition);
    vec3 base = texture(Texture, texCoord).rgb;
    float sun = dot(n, normalize(vec3(-.35, .85, .45)));
    float band = .28 + .22*smoothstep(-.06,.02,sun)
                     + .25*smoothstep(.36,.43,sun)
                     + .25*smoothstep(.77,.84,sun);
    vec3 shade = mix(vec3(.35,.40,.60), vec3(1.12,1.08,1.00), band);
    vec3 lit = base * shade + vec3(.045,.048,.07);

    // Thin moonlit edges keep the original costume colors visible even during skills.
    float grazing = 1.0 - abs(dot(n, eye));
    float rim = smoothstep(.57,.72,grazing);
    lit += vec3(.23,.33,.43) * rim * max(0.0, n.y - n.z);
    lit *= 1.0 - .48*smoothstep(.86,.97,grazing);
    vec3 edge = classLight;
    float strength = castGlow;
    if (isEvading || isInvincible) {
        edge = isEvading ? vec3(.60,.86,1.0) : vec3(.44,.96,.93);
        strength = .94;
    } else if (isCharging) {
        edge = vec3(.82,.90,1.0);
        strength = .88;
    } else if (isInvisible) {
        edge = vec3(.72,.53,.98);
        strength = .9;
    } else if (silenced) {
        edge = vec3(.95,.50,1.0);
        strength = .85;
        lit = mix(lit, vec3(.38,.13,.55), .18);
    }
    lit = mix(lit, edge, strength * (.08 + .92*rim));
    finalColor = vec4(lit, isInvisible ? .48 : 1.0);
}
