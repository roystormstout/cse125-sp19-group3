#include "Model.h"
#include <algorithm>
#include <stdexcept>
#include "../networking/KillStreak/Logger.hpp"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
glm::mat4 aiM4x4toGlmMat4(aiMatrix4x4 m);
glm::mat4 aiM3x3toGlmMat4(aiMatrix3x3 m);

unsigned int TextureFromFile(const string& path);
//static inline glm::mat4 mat4_cast(const aiMatrix4x4& m) { return glm::transpose(glm::make_mat4(&m.a1)); }

Model::Model(string const &path, string const &texPath, bool animated)
{
	isAnimated = animated;
	loadModel(path);
	textureId = TextureFromFile(texPath);
}

//TODO
//bool Model::isCollided(glm::vec3 myPos, Model * other, glm::vec3 otherPos) {
//	return bounding_sphere->isCollided(myPos, other->bounding_sphere, otherPos);
//}

// draws the model, and thus all its meshes
void Model::draw(Shader * shader, const glm::mat4 &parentMtx, const glm::mat4 &viewProjMtx)
{
	if (isAnimated && (animationMode == spawn ||
		(curr_mode == spawn && animationTime <= animation_frames[spawn][0]))) return;
	glm::mat4 modelMtx = parentMtx * localMtx;
	shader->use();
	shader->setMat4("ModelMtx", modelMtx);
	shader->setMat4("ModelViewProjMtx", viewProjMtx * modelMtx);
	if (isAnimated) {
		const float age = (animationTime - animation_frames[curr_mode][0]) / (2 * ticksPerSecond);
		const float glow = (curr_mode == skill_1 || curr_mode == skill_2) ?
			glm::clamp(1.0f - age / 0.22f, 0.0f, 1.0f) : 0;
		shader->setFloat("castGlow", glow);
		for (const auto& bone : m_BoneInfo)
			shader->setMat4(bone.BoneLocation, bone.FinalTransformation);
	}

	if (outlineId) {
		glEnable(GL_STENCIL_TEST);
		glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
		glStencilFunc(GL_ALWAYS, outlineId, 0xff);
	}
	for (auto& mesh : meshes) mesh.draw(shader, viewProjMtx, textureId);

	if (outlineId) {
		// Only draw the four one-pixel offsets outside this fighter's visible silhouette.
		// Replacing stencil on success also keeps translucent outlines from stacking.
		glStencilFunc(GL_NOTEQUAL, outlineId, 0xff);
		shader->setBool("outlinePass", true);
		for (auto& mesh : meshes) mesh.draw(shader, viewProjMtx, textureId, 4);
		shader->setBool("outlinePass", false);
		glDisable(GL_STENCIL_TEST);
	}
}

float Model::clipSeconds(int mode) const {
	const auto& clip = animation_frames.at(mode);
	return (clip[1] - clip[0]) / (2.0f * ticksPerSecond);
}

void Model::BoneTransform(float elapsedSeconds)
{
	const float step = elapsedSeconds * 2.0f * ticksPerSecond;
	const bool locked = curr_mode == die || curr_mode == spawn;
	if (animationMode != -1 && (!locked || animationMode == spawn || animationMode == die)) {
		curr_mode = animationMode;
		isPlayingActiveAnimation = true;
		animationTime = animation_frames[curr_mode][0];
		animationMode = -1;
	} else if (!isPlayingActiveAnimation && curr_mode != movementMode) {
		curr_mode = movementMode;
		animationTime = animation_frames[curr_mode][0];
	} else {
		animationTime += step;
	}
	const auto& clip = animation_frames[curr_mode];
	// Movement starts on the server immediately. Keep just the release pose, not the full follow-through.
	const bool mobile = curr_mode == skill_1 || curr_mode == skill_2 || curr_mode == evade || curr_mode == projectile;
	const bool movingAfterRelease = mobile && movementMode == run &&
		animationTime - clip[0] >= CAST_RELEASE_SECONDS * 2.0f * ticksPerSecond;
	if (animationTime >= clip[1] || movingAfterRelease) {
		if (curr_mode == die) {
			animationTime = clip[1];
		} else if (isPlayingActiveAnimation) {
			isPlayingActiveAnimation = false;
			curr_mode = movementMode;
			animationTime = animation_frames[curr_mode][0];
		} else {
			animationTime = clip[0] + fmod(animationTime - clip[0], clip[1] - clip[0]);
		}
	}

	ReadNodeHeirarchy(animationTime, scene->mRootNode, glm::mat4(1.0f));
}


void Model::loadModel(string const &path)
{
	// read file via ASSIMP
	scene = importer.ReadFile(path, aiProcess_Triangulate | aiProcess_FlipUVs); // | aiProcess_GenSmoothNormals);
	// check for errors
	if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) // if is Not Zero
	{
		throw std::runtime_error("Failed to import " + path + ": " + importer.GetErrorString());
	}
	// retrieve the directory path of the filepath
	directory = path.substr(0, path.find_last_of('/'));

	// store global inverse transform matrix
	globalInverseTransform = glm::inverse(aiM4x4toGlmMat4(scene->mRootNode->mTransformation));

	unsigned int numVertices = 0;
	unsigned int numIndices = 0;

	// process each mesh located at the current node
	for (unsigned int i = 0; i < scene->mNumMeshes; i++)
	{
		// the node object only contains indices to index the actual objects in the scene. 
		// the scene contains all the data, node is just to keep stuff organized (like relations between nodes).
		meshesData.push_back(
			MeshData{ scene->mMeshes[i]->mMaterialIndex,
			scene->mMeshes[i]->mNumFaces * 3,
			numVertices,
			numIndices }
		);
		numVertices += scene->mMeshes[i]->mNumVertices;
		numIndices += meshesData[i].numIndices;
	}

	vector<Vertex> vertices;
	vector<unsigned int> indices;
	vector<Texture> textures;

	for (unsigned int i = 0; i < scene->mNumMeshes; i++) {
		processMesh(vertices, indices, textures, i, scene->mMeshes[i], scene);
	}
	if (isAnimated)
		bindAttachments(scene->mRootNode, vertices);
	else
		normalize(vertices);
	/*std::vector<glm::vec3> verticePosVector;
	for (auto& vertex : vertices) {
		verticePosVector.push_back(vertex.Position);
	}
	const float * flat_array = &verticePosVector[0].x;
	bounding_sphere = new Sphere(flat_array, (unsigned)vertices.size(), sizeof(float[3]), 3, NULL, 500, 36, 18, true);*/
	meshes.push_back(Mesh(vertices, indices, textures));

	if (!isAnimated) return;
	if (!scene->HasAnimations()) throw std::runtime_error("No animation track in " + path);
	const auto animation = scene->mAnimations[0];
	for (unsigned i = 0; i < animation->mNumChannels; ++i) {
		const auto channel = animation->mChannels[i];
		m_ChannelMapping[channel->mNodeName.C_Str()] = channel;
	}
}

// Rigid equipment has a parent joint but no skin weights of its own.
void Model::bindAttachments(const aiNode* node, vector<Vertex>& vertices)
{
	for (unsigned i = 0; i < node->mNumMeshes; ++i) {
		const auto index = node->mMeshes[i];
		const auto mesh = scene->mMeshes[index];
		if (mesh->HasBones()) continue;
		const auto bone = registerBone(node->mName.C_Str(), glm::mat4(1.0f));
		for (unsigned j = 0; j < mesh->mNumVertices; ++j) {
			auto& vertex = vertices[meshesData[index].baseVertex + j];
			vertex.IDs[0] = bone;
			vertex.Weights[0] = 1.0f;
		}
	}
	for (unsigned i = 0; i < node->mNumChildren; ++i)
		bindAttachments(node->mChildren[i], vertices);
}

void Model::normalize(vector<Vertex>& vertices) {
	float min_x, max_x, min_y, max_y, min_z, max_z;
	min_x = 100000.0f;
	max_x = -100000.0f;
	min_y = 100000.0f;
	max_y = -100000.0f;
	min_z = 100000.0f;
	max_z = -100000.0f;
	for (int i = 0; i < vertices.size(); i++) {
		if (min_x > vertices[i].Position.x)
			min_x = vertices[i].Position.x;
		if (max_x < vertices[i].Position.x)
			max_x = vertices[i].Position.x;

		if (min_y > vertices[i].Position.y)
			min_y = vertices[i].Position.y;
		if (max_y < vertices[i].Position.y)
			max_y = vertices[i].Position.y;

		if (min_z > vertices[i].Position.z)
			min_z = vertices[i].Position.z;
		if (max_z < vertices[i].Position.z)
			max_z = vertices[i].Position.z;
	}
	float mid_x = (min_x + max_x) / 2;
	float mid_y = (min_y + max_y) / 2;
	float mid_z = (min_z + max_z) / 2;

	float range_x = max_x - min_x;
	float max = range_x;
	float range_y = max_y - min_y;
	float range_z = max_z - min_z;
	if (max < range_y)
		max = range_y;
	if (max < range_z)
		max = range_z;

	//printf("The model is centered at : %f %f %f \n", mid_x, mid_y, mid_z);
	for (int i = 0; i < vertices.size(); i++) {
		vertices[i].Position.x = (vertices[i].Position.x - mid_x);// *2 / max;
		vertices[i].Position.y = (vertices[i].Position.y - mid_y) + range_y/2;// *2 / max;
		vertices[i].Position.z = (vertices[i].Position.z - mid_z);// *2 / max;
	}
}


void Model::processMesh(vector<Vertex>& vertices, vector<unsigned int>& indices, vector<Texture>& textures, unsigned int meshIndex, aiMesh *mesh, const aiScene *scene)
{
	// Walk through each of the mesh's vertices
	for (unsigned int i = 0; i < mesh->mNumVertices; i++)
	{
		Vertex vertex;
		glm::vec3 vector; // we declare a placeholder vector since assimp uses its own vector class that doesn't directly convert to glm's vec3 class so we transfer the data to this placeholder glm::vec3 first.
							// positions
		vector.x = mesh->mVertices[i].x;
		vector.y = mesh->mVertices[i].y;
		vector.z = mesh->mVertices[i].z;
		vertex.Position = vector;
		// normals
		if (mesh->mNormals) {
			vector.x = mesh->mNormals[i].x;
			vector.y = mesh->mNormals[i].y;
			vector.z = mesh->mNormals[i].z;
			vertex.Normal = vector;
		}
		// texture coordinates
		if (mesh->mTextureCoords[0]) // does the mesh contain texture coordinates?
		{
			glm::vec2 vec;
			// a vertex can contain up to 8 different texture coordinates. We thus make the assumption that we won't 
			// use models where a vertex can have multiple texture coordinates so we always take the first set (0).
			vec.x = mesh->mTextureCoords[0][i].x;
			vec.y = mesh->mTextureCoords[0][i].y;
			vertex.TexCoords = vec;
		}
		else
			vertex.TexCoords = glm::vec2(0.0f, 0.0f);
		vertices.push_back(vertex);
	}
	//printf("size of vertices is %d", vertices.size());
	//if(!isAnimated)
	//	normalize(vertices);
	// now wak through each of the mesh's faces (a face is a mesh its triangle) and retrieve the corresponding vertex indices.
	for (unsigned int i = 0; i < mesh->mNumFaces; i++)
	{
		aiFace face = mesh->mFaces[i];
		// retrieve all indices of the face and store them in the indices vector
		for (unsigned int j = 0; j < face.mNumIndices; j++)
			indices.push_back(meshesData[meshIndex].baseVertex + face.mIndices[j]);
	}

	/*
	// process materials
	aiMaterial* material = scene->mMaterials[mesh->mMaterialIndex];
	// we assume a convention for sampler names in the shaders. Each diffuse texture should be named
	// as 'texture_diffuseN' where N is a sequential number ranging from 1 to MAX_SAMPLER_NUMBER. 
	// Same applies to other texture as the following list summarizes:
	// diffuse: texture_diffuseN
	// specular: texture_specularN
	// normal: texture_normalN

	// 1. diffuse maps
	vector<Texture> diffuseMaps = loadMaterialTextures(material, aiTextureType_DIFFUSE, "texture_diffuse");
	textures.insert(textures.end(), diffuseMaps.begin(), diffuseMaps.end());
	// 2. specular maps
	vector<Texture> specularMaps = loadMaterialTextures(material, aiTextureType_SPECULAR, "texture_specular");
	textures.insert(textures.end(), specularMaps.begin(), specularMaps.end());
	// 3. normal maps
	std::vector<Texture> normalMaps = loadMaterialTextures(material, aiTextureType_HEIGHT, "texture_normal");
	textures.insert(textures.end(), normalMaps.begin(), normalMaps.end());
	// 4. height maps
	std::vector<Texture> heightMaps = loadMaterialTextures(material, aiTextureType_AMBIENT, "texture_height");
	textures.insert(textures.end(), heightMaps.begin(), heightMaps.end());
	*/

	// process bones
	LoadBones(meshIndex, mesh, vertices);
}

// checks all material textures of a given type and loads the textures if they're not loaded yet.
// the required info is returned as a Texture struct.
vector<Texture> Model::loadMaterialTextures(aiMaterial *mat, aiTextureType type, string typeName)
{
	vector<Texture> textures;
	for (unsigned int i = 0; i < mat->GetTextureCount(type); i++)
	{
		aiString str;
		mat->GetTexture(type, i, &str);
		// check if texture was loaded before and if so, continue to next iteration: skip loading a new texture
		bool skip = false;
		for (unsigned int j = 0; j < textures_loaded.size(); j++)
		{
			if (std::strcmp(textures_loaded[j].path.data(), str.C_Str()) == 0)
			{
				textures.push_back(textures_loaded[j]);
				skip = true; // a texture with the same filepath has already been loaded, continue to next one. (optimization)
				break;
			}
		}
		if (!skip)
		{   // if texture hasn't been loaded already, load it
			Texture texture;
			//texture.id = TextureFromFile(str.C_Str(), this->directory);
			texture.type = typeName;
			texture.path = str.C_Str();
			textures.push_back(texture);
			textures_loaded.push_back(texture);  // store it as texture loaded for entire model, to ensure we won't unnecesery load duplicate textures.
		}
	}
	return textures;
}

unsigned Model::registerBone(const string& name, const glm::mat4& offset)
{
	const auto result = m_BoneMapping.emplace(name, m_NumBones);
	if (result.second) {
		m_BoneInfo.push_back({ offset, glm::mat4(1.0f), "BoneMtx[" + to_string(m_NumBones) + "]", name });
		++m_NumBones;
	}
	return result.first->second;
}

void Model::LoadBones(unsigned int meshIndex, const aiMesh* mesh, vector<Vertex> &vertices)
{
	for (unsigned int i = 0; i < mesh->mNumBones; i++) {
		const auto bone = mesh->mBones[i];
		const auto BoneIndex = registerBone(bone->mName.C_Str(), aiM4x4toGlmMat4(bone->mOffsetMatrix));

		for (unsigned int j = 0; j < mesh->mBones[i]->mNumWeights; j++) {
			unsigned int VertexID = meshesData[meshIndex].baseVertex + mesh->mBones[i]->mWeights[j].mVertexId;
			float Weight = mesh->mBones[i]->mWeights[j].mWeight;
			for (unsigned int k = 0; k < NUM_BONES_PER_VERTEX; k++) {
				if (vertices[VertexID].Weights[k] == 0.0) {
					vertices[VertexID].IDs[k] = BoneIndex;
					vertices[VertexID].Weights[k] = Weight;
					//printf("set vertex %d index %d with weight %f of bone %d\n", VertexID, k, Weight, BoneIndex);
					break;
				}
				if (k == NUM_BONES_PER_VERTEX - 1) {
					printf("not enough bone index space on vertex %d", VertexID);
				}
			}
		}
	}
}

glm::mat4 aiM4x4toGlmMat4(aiMatrix4x4 m) {
	return glm::transpose(glm::mat4(m[0][0], m[0][1], m[0][2], m[0][3],
		m[1][0], m[1][1], m[1][2], m[1][3],
		m[2][0], m[2][1], m[2][2], m[2][3],
		m[3][0], m[3][1], m[3][2], m[3][3]));
}

glm::mat4 aiM3x3toGlmMat4(aiMatrix3x3 m) {
	return glm::mat4(m[0][0], m[0][1], m[0][2], 0,
		m[1][0], m[1][1], m[1][2], 0,
		m[2][0], m[2][1], m[2][2], 0,
		0, 0, 0, 1);
}

void Model::ReadNodeHeirarchy(float AnimationTime, const aiNode* pNode, const glm::mat4& ParentTransform)
{
	string NodeName(pNode->mName.data);

	glm::mat4 NodeTransformation = aiM4x4toGlmMat4(pNode->mTransformation);

	// Assimp 4 exports the King's bind offsets as unnamed wrappers around
	// joints whose animation channels already include those offsets.
	if (NodeName.empty() && pNode->mNumChildren == 1 &&
		m_ChannelMapping.count(pNode->mChildren[0]->mName.C_Str()))
		NodeTransformation = glm::mat4(1.0f);

	const auto channel = m_ChannelMapping.find(NodeName);
	if (channel != m_ChannelMapping.end()) {
		const auto pNodeAnim = channel->second;
		// Interpolate scaling and generate scaling transformation matrix
		aiVector3D Scaling;
		CalcInterpolatedScaling(Scaling, AnimationTime, pNodeAnim);
		glm::mat4 ScalingM = glm::scale(glm::mat4(1.0f), glm::vec3(Scaling.x, Scaling.y, Scaling.z));

		// Interpolate rotation and generate rotation transformation matrix
		aiQuaternion RotationQ;
		CalcInterpolatedRotation(RotationQ, AnimationTime, pNodeAnim);
		glm::mat4 RotationM = glm::mat4_cast(glm::quat(RotationQ.w, RotationQ.x, RotationQ.y, RotationQ.z));
		//glm::mat4 RotationM = aiM4x4toGlmMat4(aiMatrix4x4(RotationQ.GetMatrix()));

		// Interpolate translation and generate translation transformation matrix
		aiVector3D Translation;
		CalcInterpolatedPosition(Translation, AnimationTime, pNodeAnim);
		glm::mat4 TranslationM = glm::translate(glm::mat4(1.0f), glm::vec3(Translation.x, Translation.y, Translation.z));

		// Combine the above transformations
		NodeTransformation = TranslationM * 
			//glm::mat4(glm::mat3(mat4_cast(pNode->mTransformation))) * 
			RotationM * 
			ScalingM;
	}

	glm::mat4 WorldTransformation = ParentTransform * NodeTransformation;

	if (m_BoneMapping.find(NodeName) != m_BoneMapping.end()) {
		unsigned int BoneIndex = m_BoneMapping[NodeName];
		m_BoneInfo[BoneIndex].FinalTransformation = globalInverseTransform * WorldTransformation *
			m_BoneInfo[BoneIndex].BoneOffset;
		if ((NodeName == "crossbow_loaded" && curr_mode == projectile) ||
			(NodeName == "crossbow_empty" && curr_mode != projectile))
			m_BoneInfo[BoneIndex].FinalTransformation = glm::scale(WorldTransformation, glm::vec3(0));
	}

	for (unsigned int i = 0; i < pNode->mNumChildren; i++) {
		ReadNodeHeirarchy(AnimationTime, pNode->mChildren[i], WorldTransformation);
	}
}

// BoneTransform already loops the selected clip. Track keys have absolute times;
// adding the first key's time again advances some rigs into the next clip.
template<class Key, class Value, class Interpolate>
static void sampleTrack(Value& out, double time, const Key* keys, unsigned count, Interpolate interpolate) {
	if (!count) throw std::runtime_error("Animation channel has no keys");
	if (time <= keys[0].mTime) {
		out = keys[0].mValue;
		return;
	}
	if (time >= keys[count-1].mTime) {
		out = keys[count-1].mValue;
		return;
	}
	const auto* next = std::upper_bound(keys, keys+count, time,
		[](double t, const Key& key) { return t < key.mTime; });
	const auto& prev = *(next-1);
	const float factor = static_cast<float>((time-prev.mTime) / (next->mTime-prev.mTime));
	out = interpolate(prev.mValue, next->mValue, factor);
}

static aiVector3D interpolateVector(const aiVector3D& a, const aiVector3D& b, float factor) {
	return (1-factor)*a + factor*b;
}

void Model::CalcInterpolatedScaling(aiVector3D& out, float time, const aiNodeAnim* channel) {
	sampleTrack(out, time, channel->mScalingKeys, channel->mNumScalingKeys, interpolateVector);
}

void Model::CalcInterpolatedPosition(aiVector3D& out, float time, const aiNodeAnim* channel) {
	sampleTrack(out, time, channel->mPositionKeys, channel->mNumPositionKeys, interpolateVector);
}

void Model::CalcInterpolatedRotation(aiQuaternion& out, float time, const aiNodeAnim* channel) {
	sampleTrack(out, time, channel->mRotationKeys, channel->mNumRotationKeys,
		[](const aiQuaternion& a, const aiQuaternion& b, float factor) {
			aiQuaternion rotation;
			aiQuaternion::Interpolate(rotation, a, b, factor);
			return rotation.Normalize();
		});
}

unsigned int TextureFromFile(const string& path)
{
	unsigned int textureID;
	glGenTextures(1, &textureID);

	int width, height, nrComponents;
	unsigned char *data = stbi_load(path.c_str(), &width, &height, &nrComponents, 0);
	if (data)
	{
		GLenum format;
		if (nrComponents == 1)
			format = GL_RED;
		else if (nrComponents == 3)
			format = GL_RGB;
		else if (nrComponents == 4)
			format = GL_RGBA;

		glBindTexture(GL_TEXTURE_2D, textureID);
		glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);
		glGenerateMipmap(GL_TEXTURE_2D);

		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

		stbi_image_free(data);
	}
	else
	{
		printf("Texture failed to load at path: %s\n", path);
		stbi_image_free(data);
	}

	return textureID;
}