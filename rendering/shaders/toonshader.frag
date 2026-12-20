#version 330 core

in vec3 fragPosition;
in vec3 localOffset;
in vec3 fragNormal;
in vec2 texCoord;

uniform int UseTex = 0;
uniform int materialId = 0;
uniform sampler2D Texture;
uniform vec3 cameraPosition;
uniform vec3 focusPosition;
uniform bool trackPlayer;
uniform float ambientTime;

uniform vec3 ambientColor = vec3(0.21, 0.22, 0.28);
uniform vec3 lightDirection = normalize(vec3(5, 15, 10));
uniform vec3 lightColor = vec3(0.63, 0.68, 0.84);

uniform vec4 color = vec4(1);

out vec4 finalColor;

float getLightFactor(float intensity) {
	float factor = 0.1;
	if (intensity > 0.8) factor = 1.0;
	else if (intensity > 0.3) factor = 0.6;
	else if (intensity > 0.0) factor = 0.3;
	return factor;
}

void main() {
	if (trackPlayer && materialId >= 100 && materialId < 200) {
		// Cut out only scenery between the camera and the player, never attacks.
		vec3 viewRay = normalize(cameraPosition - focusPosition);
		vec3 offset = fragPosition - focusPosition;
		float depth = dot(offset, viewRay);
		if (depth > 0.0) {
			float dist = length(offset - depth*viewRay);
			vec2 pixel = floor(gl_FragCoord.xy * .5);
			float check = mod(pixel.x + pixel.y*3.0, 4.0);
			if (dist < 4.5 && check >= 1.0 + 3.0*smoothstep(2.8,4.5,dist)) discard;
		}
	}
	vec3 normal = normalize(fragNormal);
	float intensity = dot(lightDirection, normal);
	float lightFactor = getLightFactor(intensity);
	vec3 diffuseColor = lightColor * max(0, intensity);
	vec4 surface = UseTex == 0 ? color : texture(Texture, texCoord);
	vec3 lit = (.18 + .82*lightFactor) * (ambientColor + diffuseColor) * surface.rgb;
	if (materialId >= 100 && materialId < 200) {
		float rim = 1.0 - abs(dot(normal, normalize(cameraPosition-fragPosition)));
		lit += vec3(.06,.115,.17)*smoothstep(.70,.82,rim)*max(0.0,normal.y-normal.z);
		lit *= .67 + .33*smoothstep(.0,2.3,localOffset.y);
		lit = mix(lit, vec3(.105,.125,.195), .33*smoothstep(24.0,65.0,length(fragPosition.xz-focusPosition.xz)));
	}
	if (materialId == 107) {
		vec2 origin = fragPosition.xz - localOffset.xz;
		float ember = .73 + .19*sin(ambientTime*2.4 + origin.x*.55) + .08*sin(ambientTime*4.7 + origin.y);
		// The skull projects slightly beyond the center of its square stone cap.
		vec2 cap = abs(localOffset.xz + vec2(0.0, .045));
		float edge = max(cap.x, cap.y);
		if (localOffset.y > 3.36 && normal.y > .3) {
			float mark = cap.x + cap.y;
			if (origin.x < 70.0) mark = edge;
			if (origin.x > 94.0) mark = max(.65*cap.x + cap.y, cap.x);
			lit = mix(lit, vec3(.21,.24,.31), .74);
			if (abs(mark-.82) < .10) lit = vec3(.62,.49,.32);
			if (mark < .32) lit = vec3(.43,.28,.15) + vec3(.46,.39,.24)*ember;
			if (edge > 1.16) lit = vec3(.08,.10,.15);
			if (edge > 1.34) lit = mix(vec3(.53,.65,.74), vec3(.32,.42,.55), step(.4,normal.z));
		} else {
			lit *= .72 + .28*smoothstep(1.0, 1.6, localOffset.y);
			if (edge > 1.58 && localOffset.y > 1.3) lit += vec3(.065,.093,.13);
		}
		if (localOffset.z > 1.65) {
			vec2 eye = abs(vec2(cap.x-.89, localOffset.y-2.08));
			lit += vec3(.79,.34,.085)*ember*(1.0-smoothstep(.15,.45,max(eye.x,eye.y)));
		}
		lit += vec3(.22,.087,.025) * ember * (1.0-smoothstep(.0,1.4,localOffset.y));
	} else if (materialId == 200) {
		lit = mix(lit, vec3(1.0,.41,.085), .35 + .22 * lightFactor);
	}
	finalColor = vec4(lit, surface.a);
}