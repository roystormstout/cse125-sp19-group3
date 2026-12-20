#version 330 core

in vec3 fragPosition;
out vec4 finalColor;
uniform sampler2D groundMask;
uniform vec2 feet[4];
uniform vec4 spellLight[4];
uniform vec3 impact;
uniform vec4 silenceWave;
uniform vec2 focus;
uniform int controlled;
uniform bool hill;
uniform vec4 hillBounds;

float grain(vec2 p) {
    vec3 v = fract(vec3(p.xyx) * vec3(.1031, .1030, .0973));
    v += dot(v, v.yzx + 33.33);
    return fract((v.x + v.y) * v.z);
}

float line(float d, float width) {
    return 1.0 - smoothstep(width, width + max(.04, fwidth(d)), abs(d));
}

void main() {
    vec2 world = fragPosition.xz;
    vec2 p = world - vec2(82.0, 33.0);
    vec2 cell = p / vec2(5.0, 3.5);
    cell.x += mod(floor(cell.y), 2.0) * .5;
    vec2 tile = floor(cell);
    vec2 edge = (.5 - abs(fract(cell) - .5)) * vec2(5.0, 3.5);
    float seam = min(edge.x, edge.y);
    float fleck = grain(floor(world * 5.0));
    float wear = grain(tile);
    float light = 1.0 - smoothstep(7.0, 57.0, length(p));
    vec3 stone = mix(vec3(.085,.087,.147), vec3(.19,.222,.293), .23 + .58*light);
    stone += (wear - .5)*.032 + (fleck - .5)*.014;
    stone *= .73 + .27*smoothstep(.018, .11, seam + .04*fleck);
    stone += .027 * line(edge.y-.15,.018) * step(.5,fract(cell.y));

    // An eight-point compass cut into the stone, deliberately dimmer than combat cues.
    vec2 q = abs(p);
    vec2 diag = abs(vec2(p.x+p.y,p.x-p.y)) * .707107;
    float r = length(p);
    float star = min(max(q.x,q.y) + 3.6*min(q.x,q.y),
                     (max(diag.x,diag.y) + 3.6*min(diag.x,diag.y))*1.35);
    float engraving = max(line(r-10.2,.065), line(r-9.65,.028));
    engraving = max(engraving, line(star-8.7,.19)*step(2.3,r));
    engraving = max(engraving, line(q.x+q.y-2.25,.12));
    float ticks = min(min(q.x,q.y),min(diag.x,diag.y));
    engraving = max(engraving, line(ticks,.15)*line(r-10.0,.88));
    stone = mix(stone, vec3(.50,.43,.33), engraving * (.45 + .22*wear));

    vec2 mask = texture(groundMask, (world + vec2(48,64))/256.0).rg;
    stone *= 1.0 - .67*mask.r;
    stone += vec3(.30,.14,.05)*mask.g;
    stone *= 1.0 - .27*smoothstep(22.0,56.0,length(world-focus));
    if (hill) {
        vec2 corner = min(world-hillBounds.xy, hillBounds.zw-world);
        float d = min(corner.x,corner.y);
        stone += vec3(.08,.045,.008)*step(0.0,d);
        stone = mix(stone, vec3(.93,.67,.25), line(d,.11)*.88);
    }
    for (int i=0; i<4; ++i) {
        vec2 offset = world - feet[i];
        float dist = length(offset);
        if (spellLight[i].w > 0.0) {
            float fade = 1.0 - smoothstep(0.0,7.0,dist);
            stone += spellLight[i].rgb * spellLight[i].w * fade * fade * .50;
        }
        stone *= .35 + .65*smoothstep(.85,2.42,length(offset-vec2(-.35,.12)));
        if (i == controlled) {
            float halo = line(dist-2.15,.075) * step(.35,min(abs(offset.x),-offset.y));
            stone = mix(stone,vec3(1.0,.79,.36),halo);
        }
        if (impact.z > 0.0) {
            float dist = length(world-impact.xy);
            stone += vec3(1.0,.32,.065)*impact.z*(1.0-smoothstep(0.0,6.0,dist))*.58;
        }
        if (silenceWave.w > 0.0) {
            float d = length(world-silenceWave.xy) - silenceWave.z;
            float ripple = line(d,.055) * silenceWave.w;
            stone = mix(stone, vec3(.76,.52,.93), .55*ripple);
        }
    }
    finalColor = vec4(stone,1.0);
}
