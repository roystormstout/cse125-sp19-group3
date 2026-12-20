#version 330 core

// Interpolated values from the vertex shaders
in vec2 UV;
in vec4 tint;

// Ouput data
out vec4 FragColor;

uniform sampler2D myTextureSampler;

void main(){
	vec2 cell = (floor(UV * 8.0) + 0.5) / 8.0;
	float heat = texture(myTextureSampler, cell).a;
	if (heat < 0.20) discard;
	vec3 ember = mix(vec3(1.0, 0.31, 0.08), vec3(1.0, 0.86, 0.45), step(0.65, heat));
	FragColor = vec4(ember, tint.a);
}