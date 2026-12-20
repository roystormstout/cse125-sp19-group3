#version 330 core

layout (location = 0) in vec3 position;
layout (location = 1) in vec3 normal;
layout (location = 2) in vec2 texCoordIn;
layout (location = 3) in ivec4 BoneIDs;
layout (location = 4) in ivec4 BoneIDs_2;
layout (location = 5) in vec4 Weights;
layout (location = 6) in vec4 Weights_2;

out vec3 fragPosition;
out vec3 fragNormal;
out vec2 texCoord;

const int MAX_BONES = 100;

uniform mat4 ModelMtx = mat4(1);
uniform mat4 ModelViewProjMtx = mat4(1);
uniform mat4 BoneMtx[MAX_BONES];
uniform bool outlinePass;
uniform vec2 pixelStep;

void main() {
	mat4 BoneTransform = BoneMtx[BoneIDs[0]] * Weights[0];
		BoneTransform += BoneMtx[BoneIDs[1]] * Weights[1];
		BoneTransform += BoneMtx[BoneIDs[2]] * Weights[2];
		BoneTransform += BoneMtx[BoneIDs[3]] * Weights[3];
		BoneTransform += BoneMtx[BoneIDs_2[0]] * Weights_2[0];
		BoneTransform += BoneMtx[BoneIDs_2[1]] * Weights_2[1];
		BoneTransform += BoneMtx[BoneIDs_2[2]] * Weights_2[2];
		BoneTransform += BoneMtx[BoneIDs_2[3]] * Weights_2[3];

	// Accessories can contain rigid vertices with no bone weights.
	float total = dot(Weights + Weights_2, vec4(1.0));
	mat4 skin = total > .0001 ? BoneTransform / total : mat4(1.0);
	vec4 local = skin * vec4(position, 1.0);
	gl_Position = ModelViewProjMtx * local;
	if (outlinePass) {
		const vec2 offsets[4] = vec2[4](vec2(-1, 0), vec2(1, 0), vec2(0, -1), vec2(0, 1));
		gl_Position.xy += offsets[gl_InstanceID] * pixelStep * gl_Position.w;
		return;
	}
	fragPosition = vec3(ModelMtx * local);
	fragNormal = normalize(mat3(ModelMtx) * mat3(skin) * normal);

	texCoord = texCoordIn;
}
