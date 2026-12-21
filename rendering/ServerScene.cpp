#include "ServerScene.h"
#include "nlohmann\json.hpp"
#include <fstream>
#include <stdexcept>
#include "../networking/KillStreak/Logger.hpp"
#include <assimp/Importer.hpp>
#include <assimp/scene.h>
using json = nlohmann::json;

#define DEFAULT_X 666
#define DEFAULT_Z 666

// skill_id's
#define VULNERABLE         -2
#define UNEVADE            -1
#define EVADE				0
#define PROJECTILE			1
#define PYROBLAST			2
#define DRAGONS_BREATH		3
#define ASSASSIN_PROJECTILE	11
#define INVISIBILITY		12
#define SPRINT			    13
#define VISIBILITY          14
#define UNSPRINT            15
#define WHIRLWIND			22
#define CHARGE				23
#define ROYAL_CROSS			32
#define SUBJUGATION			33
#define UNSILENCE           34
#define END_SILENCE_HEMISPHERE 35

static const Point arenaCenter(82, 0, 33);
static constexpr float rivalDistance = 21.f;

ServerScene::ServerScene(LeaderBoard* leaderBoard, unordered_map<unsigned int, PlayerMetadata*>* playerMetadatas,
	unordered_map<unsigned int, Skill>* skill_map, unordered_map<ArcheType, vector<unsigned int>> *archetype_skillset)
{
	root = new Transform(0, glm::mat4(1.0f));
	serverSceneGraphMap.insert({ root->node_id, root });
	nodeIdCounter++;
	playerRoot = new Transform(nodeIdCounter, glm::mat4(1.0f));
	serverSceneGraphMap.insert({ playerRoot->node_id, playerRoot });
	root->addChild(nodeIdCounter);
	nodeIdCounter++;
	skillRoot = new Transform(nodeIdCounter, glm::mat4(1.0f));
	serverSceneGraphMap.insert({ skillRoot->node_id, skillRoot });
	root->addChild(nodeIdCounter);

	this->skill_map = skill_map;
	this->archetype_skillset = archetype_skillset;
	this->leaderBoard = leaderBoard;	
	this->playerMetadatas = playerMetadatas;

	if (isPractice()) {
		spawn_loc[0] = Point(68, 0, 33);
		spawn_loc[PRACTICE_TARGET] = Point(82, 0, 33);
	}
	if (isArena()) {
		// Rotate the square slightly to clear the northern tomb and southern graves.
		const Point west(-28, 0, 6), north(-6, 0, -28);
		spawn_loc = {arenaCenter + west, arenaCenter + north, arenaCenter - west, arenaCenter - north};
	}

	initModelPhysics();
}

ServerScene::~ServerScene() {
	delete root;
}

void processMesh(vector<Vertex>& vertices, vector<unsigned int>& indices, aiMesh *mesh)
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
	
	for (unsigned int i = 0; i < mesh->mNumFaces; i++)
	{
		aiFace face = mesh->mFaces[i];
		// retrieve all indices of the face and store them in the indices vector
		for (unsigned int j = 0; j < face.mNumIndices; j++)
			indices.push_back(face.mIndices[j]);
	}
}
	// process materials
glm::vec3 findDimensions(vector<Vertex>& vertices) {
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
	return glm::vec3(range_x, range_y, range_z);
}


glm::vec3 findCubeDimensions(string const &path) {
	Assimp::Importer importer;
	auto scene = importer.ReadFile(path, aiProcess_Triangulate | aiProcess_FlipUVs); // | aiProcess_GenSmoothNormals);
																				// check for errors
	if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) // if is Not Zero
	{
		cout << "ERROR::ASSIMP:: " << importer.GetErrorString() << endl;
		return glm::vec3(1.0f);
	}
	vector<Vertex> vertices;
	vector<unsigned int> indices;
	vector<Texture> textures;

	for (unsigned int i = 0; i < scene->mNumMeshes; i++) {
		processMesh(vertices, indices, scene->mMeshes[i]);
	}
	return findDimensions(vertices);
	
}

void ServerScene::initModelPhysics() {
	ifstream json_file("../model_paths.json");
	json jsonObjs = json::parse(json_file);
	for (auto & obj : jsonObjs["data"]) {
		model_radius.insert({ (unsigned int)obj["model_id"], (float)obj["radius"] });
		if (!obj["animated"]) {
			glm::vec3 size = findCubeDimensions(obj["path"]);
			model_boundingbox.insert({ (unsigned int)obj["model_id"],  size });
		}
	}
}


void ServerScene::initEnv() {
	ifstream json_file("../env_model_locations.json");
	unsigned int envCounter = 4000000000;
	float clearance = 0;
	for (auto type : {MAGE, ASSASSIN, WARRIOR, KING}) clearance = std::max(clearance, model_radius.at(type));
	json jsonObjs = json::parse(json_file);
	for (auto & obj : jsonObjs["data"]) {
		Transform * envobj = new Transform(envCounter++, glm::translate(glm::mat4(1.0f), glm::vec3((float)(obj["translate"][0]), (float)(obj["translate"][1]), (float)(obj["translate"][2]))),
		glm::rotate(glm::mat4(1.0f), (float)obj["rotate"] / 180.0f * glm::pi<float>(), glm::vec3(0, 1, 0)),
		glm::scale(glm::mat4(1.0f), glm::vec3((float)obj["scale"], (float)obj["scale"], (float)obj["scale"])));
		envobj->initialRotation = (float)obj["rotate"];
		envobj->model_ids.insert((int)obj["model_id"]);
		env_objs.push_back(envobj);
		const auto model = *envobj->model_ids.begin();
		navigation.addObstacle(Point(envobj->translation[3]), envobj->collisionSize(model_boundingbox.at(model)),
			clearance, model == 100); // Fence segments bound the playable map.
	}
	navigation.build();
	if (isPractice()) return;

	// Sample only the inner courtyard, not the space beyond the perimeter gates.
	respawnSites.clear();
	for (int x = -36; x <= 36; x += 2) {
		for (int z = -28; z <= 28; z += 2) {
			const Point site = arenaCenter + Point(x, 0, z);
			if (glm::distance(site, arenaCenter) < 22.f || !navigation.walkable(site, 2.f)) continue;
			if (std::find(spawn_loc.begin(), spawn_loc.end(), site) != spawn_loc.end()) continue;
			// The planner can return a partial path for an unreachable destination.
			const auto path = navigation.route(site, arenaCenter);
			if (!path.empty() && path.front() == arenaCenter) respawnSites.push_back(site);
		}
	}

	if (respawnSites.empty()) throw std::runtime_error("No reachable respawn sites in the courtyard");
}

void ServerScene::setSpawnShield(ScenePlayer& player, bool active) {
	player.isInvincible = active;
	player.playerRoot->isInvincible = active;
	// Cover the spawn clip and leave a short window to move into cover.
	protectedUntil[player.player_id] = active ? time + 1.8 : 0.0;
}

void ServerScene::addPlayer(unsigned int playerId, ArcheType modelType) {
	nodeIdCounter++;
	ifstream json_file("../model_paths.json");
	json jsonObjs = json::parse(json_file);
	Transform * playerObj = nullptr;
	for (auto & obj : jsonObjs["data"]) {
		if (modelType == (unsigned int)obj["model_id"]) {
			playerObj = new Transform(nodeIdCounter, glm::translate(glm::mat4(1.0f), glm::vec3(0)),
				glm::rotate(glm::mat4(1.0f), (float)obj["rotate_angle"] / 180.0f * glm::pi<float>(), glm::vec3((float)(obj["rotate_axis"][0]), (float)(obj["rotate_axis"][1]), (float)(obj["rotate_axis"][2]))),
				glm::scale(glm::mat4(1.0f), glm::vec3((float)obj["scale"])));
			break;
		}
	}
	/*Transform * playerObj = new Transform(nodeIdCounter, glm::translate(glm::mat4(1.0f), glm::vec3(0, 0, 0)),
		glm::rotate(glm::mat4(1.0f), 0 / 180.0f * glm::pi<float>(), glm::vec3(1, 0, 0)),
		glm::scale(glm::mat4(1.0f), glm::vec3(0.0005f)));*/
	assert(playerObj != nullptr);
	playerObj->model_ids.insert(modelType);
	playerRoot->addChild(nodeIdCounter);
	serverSceneGraphMap.insert({ nodeIdCounter, playerObj });

	// TODO: need to set model type based on player selection in lobby

	ScenePlayer player = ScenePlayer(playerId, nodeIdCounter, modelType, playerObj, this);

	player.playerRoot->translation = glm::translate(glm::mat4(1.0f), spawn_loc[playerId]);
	player.currentPos = spawn_loc[playerId];
	player.setDestination(spawn_loc[playerId]);
	player.playerRoot->update();
	if (isArena()) setSpawnShield(player, true);
	//playerMap.insert(std::pair<unsigned int, Player *>(playerId, player));
	scenePlayers.insert({ playerId, player });
	if (isArena()) rivals[playerId].thinkAt = time + 1.0 + playerId * 0.2;
}


/*
	Reset values before kill phase
*/
void ServerScene::resetScene()
{
	botSilenceUntil = 0;
	practiceShot.warning = false;
	nextShotTime = time + 3.0;
	// iterate over all clients reseting corresponding values
	for (auto& element : scenePlayers)
	{
		auto& player = element.second;
		if (isArena()) {
			rivals[player.player_id] = Rival{};
			rivals[player.player_id].thinkAt = time + 1.0 + player.player_id * 0.2;
		}

		// reset position
		player.currentPos = spawn_loc[player.player_id];
		player.playerRoot->translation = glm::translate(glm::mat4(1.0f), spawn_loc[player.player_id]);
		player.setDestination(spawn_loc[player.player_id]);

		// reset is_silence
		unordered_map<unsigned int, PlayerMetadata*>::iterator p_it = playerMetadatas->find(player.player_id);
		PlayerMetadata* metaData = p_it->second;
		metaData->silenced = false;
		player.isSilenced = false;
		auto & childs = player.playerRoot->children_ids;

		auto childIter = childs.begin();
		while (childIter != childs.end()) {
			auto & child_id = *childIter;
			auto silenceNode = serverSceneGraphMap[child_id];
			auto mids = silenceNode->model_ids;
			if (mids.find(300) != mids.end() || mids.find(301) != mids.end()) { // think it will work; what if they have both models? not possible idont think
				serverSceneGraphMap.erase(child_id);
				player.playerRoot->removeChild(child_id);
				delete(silenceNode);
				break;
			}
			else {
				childIter++;
			}
		}

		// is_charge
		player.warriorIsChargingServer = false;

		// death state
		player.isAlive = true;
		metaData->alive = true;

		// invisibility
		int node_id = player.root_id;
		serverSceneGraphMap[node_id]->enabled = true;
		serverSceneGraphMap[node_id]->isInvisible = false;

		// clear remaining data
		player.movementMode = idle;
		player.aimUntil = 0;
		player.animationMode = spawn;
		player.playerRoot->update();
		player.lastKiller = -1;
		player.lastSkill = -1;
		player.isEvading = false;
		serverSceneGraphMap[node_id]->isEvading = false;

		// clear projectiles
		auto skillIter = skills.begin();
		while (skillIter != skills.end()) {
			auto & skill = *skillIter;
			serverSceneGraphMap.erase(skill.node->node_id);
			skillRoot->removeChild(skill.node->node_id);
			delete(skill.node);
			skillIter = skills.erase(skillIter);
		}

		// reset speed
		player.speed = player.default_speed; 
		
		// Invinciblity
		setSpawnShield(player, isArena());
	}

	warriorIsCharging = false;

}

void ServerScene::updatePracticeTarget(int roundNumber)
{
	auto& target = scenePlayers.at(PRACTICE_TARGET);
	auto& human = scenePlayers.at(0);
	auto& alive = playerMetadatas->at(PRACTICE_TARGET)->alive;
	if (!alive) {
		if (time < targetRespawnTime) return;
		alive = true;
		target.animationMode = spawn;
		nextShotTime = time + 2.0;
	}

	// Teach leading and dodging separately before combining them.
	const bool strafe = roundNumber == 2 || roundNumber >= 4;
	if (strafe && !practiceShot.warning && glm::distance(target.currentPos, target.destination) < 0.6f) {
		const auto center = spawn_loc[PRACTICE_TARGET];
		target.speed = roundNumber == TOTAL_ROUNDS ? 0.15f : 0.09f;
		const float offset = target.currentPos.z >= center.z ? -6.0f : 6.0f;
		handlePlayerMovement(PRACTICE_TARGET, center + Point(0, 0, offset));
	}
	if (roundNumber < 3) return;

	const auto delta = human.currentPos - target.currentPos;
	if (!playerMetadatas->at(0)->alive || human.isInvincible || human.playerRoot->isInvisible || target.isSilenced) {
		practiceShot.warning = false;
		nextShotTime = time + 1.5;
		return;
	}
	if (time < nextShotTime) return;
	if (!practiceShot.warning) {
		if (glm::length(delta) < 0.1f || glm::length(delta) > 25.0f) return;
		// Lock aim at the start of the wind-up. Never track a successful dodge.
		target.setDestination(target.currentPos);
		target.face(delta);
		practiceShot.destination = target.currentPos + glm::normalize(delta) * 25.0f;
		practiceShot.warning = true;
		nextShotTime = time + (roundNumber == TOTAL_ROUNDS ? 0.8 : 1.3);
	} else {
		auto shot = skill_map->at(PROJECTILE);
		shot.speed = 0.4f;
		createSceneProjectile(PRACTICE_TARGET, practiceShot.destination, target.currentPos, shot, DEFAULT_X, DEFAULT_Z);
		practiceShot.warning = false;
		nextShotTime = time + (roundNumber == TOTAL_ROUNDS ? 2.2 : 3.2);
	}
}

ArenaTell ServerScene::attackTell(unsigned id) const {
	const auto& bot = rivals[id];
	if (bot.attack < 0) return {};
	return {bot.warningEnd, glm::clamp(float(1 - (bot.fireAt-time)/bot.windup), 0.0f, 1.0f), bot.attack};
}

float ServerScene::clearShotDistance(Point start, Point direction, float range, float step, bool charge) const {
	for (float d = step; d <= range; d += step) {
		const Point sample = start + direction * d;
		const bool blocked = charge ? !navigation.walkable(sample) :
			std::any_of(env_objs.begin(), env_objs.end(), [&](const Transform* obstacle) {
				return obstacle->blocksSphere(sample, model_radius.at(200),
					model_boundingbox.at(*obstacle->model_ids.begin()));
			});
		if (blocked) return d - step;
	}
	return range;
}

void ServerScene::castRivalSkill(unsigned id, int slot, Point aim) {
	auto& base = scenePlayers.at(id).availableSkills.at(slot);
	handlePlayerSkill(id, aim, base.skill_id, skill_map, playerMetadatas->at(id));
}

bool ServerScene::avoidThreat(unsigned id) {
	auto& bot = rivals[id];
	const auto& actor = scenePlayers.at(id);
	if (actor.isInvincible || actor.isEvading) return false;
	float soonest = 0.48f;
	Point escape(0);
	for (const auto& shot : skills) {
		if (shot.ownerId == id) continue;
		const Point offset = actor.currentPos + Point(0, 3, 0) - shot.currentPos;
		const float approach = glm::dot(offset, shot.direction);
		if (shot.speed <= 0) continue;
		const float eta = (shot.isMeteor ? shot.currentPos.y : approach) / (60.f * shot.speed);
		if (eta <= 0 || eta >= soonest) continue;
		if (shot.isMeteor) {
			if (!shot.covers(actor.currentPos)) continue;
			const Point away(offset.x, 0, offset.z);
			escape = glm::length(away) > .1f ? glm::normalize(away) : Point(1,0,0);
		} else {
			if (approach + glm::distance(shot.initPos, shot.currentPos) > shot.range) continue;
			if (glm::length(offset - approach*shot.direction) > model_radius.at(actor.modelType) + model_radius.at(200)) continue;
			if (clearShotDistance(shot.currentPos - Point(0,3,0), shot.direction, approach, shot.speed, false) + 2 < approach) continue;
			escape = Point(-shot.direction.z, 0, shot.direction.x);
			if (glm::dot(escape, offset) < 0) escape = -escape;
		}
		soonest = eta;
	}
	if (soonest >= .48f) return false;
	// Save E for unavoidable hits. A sidestep must have room on the actual map.
	if (soonest > .26f || time < bot.cooldown[0]) {
		for (float side : {1.f, -1.f}) {
			const auto dir = escape * side;
			if (clearShotDistance(actor.currentPos, dir, 6.f, .5f, true) < 6.f) continue;
			handlePlayerMovement(id, actor.currentPos + dir * 6.f);
			bot.thinkAt = time + .30;
			return true;
		}
	}
	if (time < bot.cooldown[0]) return false;
	castRivalSkill(id, 0, NULL_POINT);
	return true;
}

void ServerScene::positionRival(unsigned id, Point target, bool hill, bool protectedTarget) {
	const auto& bot = rivals[id];
	auto& actor = scenePlayers.at(id);
	const auto origin = actor.currentPos;
	const auto delta = target - origin;
	const auto forward = glm::length(delta) > .1f ? glm::normalize(delta) : Point(1,0,0);
	const Point side(-forward.z, 0, forward.x);
	const bool rushing = actor.modelType == WARRIOR && !actor.isSilenced &&
		(time >= bot.cooldown[2] || time >= bot.cooldown[3]);
	const bool ready = time >= bot.cooldown[1] || rushing;
	float preferred = 13.f;
	switch (actor.modelType) {
	case WARRIOR: preferred = rushing ? 5.f : 13.f; break;
	case KING: preferred = 12.f; break;
	case MAGE: preferred = 19.f; break;
	case ASSASSIN: preferred = 15.f; break;
	default: break;
	}
	const float spacing = protectedTarget ? std::max(14.f, preferred) : preferred;
	const float flank = (int(time / 2.6) + id) % 2 ? 1.f : -1.f;
	float best = std::numeric_limits<float>::infinity();
	Point goal = origin;
	// Compare firing angles rather than following the victim's exact position.
	for (const auto& move : {Point(0), forward, -forward, side*flank, -side*flank,
			forward+side*flank, forward-side*flank, -forward+side*flank, -forward-side*flank}) {
		const bool hold = move == Point(0);
		const Point candidate = hold ? origin : origin + glm::normalize(move) * 6.f;
		if (!navigation.walkable(candidate)) continue;
		const auto offset = target - candidate;
		const float distance = glm::length(offset);
		float score = std::abs(distance - spacing);
		if (hold && !protectedTarget) score += 2.0f;
		if (!hold && glm::dot(move, actor.nextStep()) < 0) score += 1.5f;
		if (actor.modelType == KING) score += .6f * std::min(std::abs(offset.x), std::abs(offset.z));
		if (actor.modelType == ASSASSIN) score -= 2.f * glm::dot(move, side)*flank;
		if (distance > .1f && distance < 27.f) {
			const bool cover = clearShotDistance(candidate, offset/distance, distance, 1.f, false) + 1.f < distance;
			if (cover) score += ready && !protectedTarget ? 6.f : -3.f;
		}
		for (const auto& other : scenePlayers) {
			if (other.first == id || other.first == bot.target || !playerMetadatas->at(other.first)->alive ||
				other.second.playerRoot->isInvisible) continue;
			score += std::max(0.f, 9.f-glm::distance(candidate, other.second.currentPos));
		}
		if (hill) {
			const Point inside = glm::clamp(candidate, Point(HILL_LEFT+2,0,HILL_TOP+2), Point(HILL_RIGHT-2,0,HILL_BOTTOM-2));
			score += 2.f * glm::distance(candidate, inside);
		}
		if (score < best) { best = score; goal = candidate; }
	}
	if (goal != origin) handlePlayerMovement(id, goal);
	else actor.setDestination(origin);
}

void ServerScene::updateRival(unsigned id, int roundNumber) {
	auto& bot = rivals[id];
	auto& actor = scenePlayers.at(id);
	auto* stats = playerMetadatas->at(id);
	// Silence must expire even if the King dies and respawns.
	if (actor.modelType == KING && botSilenceUntil > 0 && time >= botSilenceUntil) {
		handlePlayerSkill(id, NULL_POINT, UNSILENCE, skill_map, stats);
		botSilenceUntil = 0;
	}
	if (!stats->alive) {
		if (time >= bot.respawnAt) {
			handlePlayerRespawn(id);
		}
		return;
	}
	if (actor.isEvading && time >= bot.evadeUntil) {
		handlePlayerSkill(id, NULL_POINT, UNEVADE, skill_map, stats);
	}
	if (bot.stealthUntil > 0 && time >= bot.stealthUntil) {
		handlePlayerSkill(id, NULL_POINT, VISIBILITY, skill_map, stats);
		bot.stealthUntil = 0;
	}
	if (bot.sprintUntil > 0 && time >= bot.sprintUntil) {
		handlePlayerSkill(id, NULL_POINT, UNSPRINT, skill_map, stats);
		bot.sprintUntil = 0;
	}
	if (time < bot.thinkAt || actor.warriorIsChargingServer) return;

	// Commit to the spot, not the victim. Moving, stealth and cover can beat the shot.
	if (bot.attack >= 0) {
		if (time < bot.fireAt) return;
		const int slot = bot.attack;
		bot.attack = -1;
		if ((slot == 1 || !actor.isSilenced) && playerMetadatas->at(bot.target)->alive &&
			!scenePlayers.at(bot.target).isInvincible)
			castRivalSkill(id, slot, bot.aim);
		bot.thinkAt = time + 0.45;
		return;
	}

	bot.thinkAt = time + 0.22 + 0.02 * id;
	if (avoidThreat(id)) return;
	const bool hill = roundNumber == 3 || roundNumber == 4;
	int choice = -1;
	int nearby = 0;
	int clustered = 0;
	float best = 1e6f;
	const auto type = actor.modelType;
	for (unsigned other = 0; other < ARENA_SIZE; ++other) {
		const auto& candidate = scenePlayers.at(other);
		if (other == id || !playerMetadatas->at(other)->alive || candidate.playerRoot->isInvisible) continue;
		const auto offset = candidate.currentPos - actor.currentPos;
		const float distance = glm::length(offset);
		if (!candidate.isInvincible && !candidate.isEvading && distance <= 25.f) ++nearby;
		if (!candidate.isInvincible && !candidate.isEvading && distance <= 14.f) ++clustered;
		float score = distance - (other == bot.target ? 4.f : 0.f)
			- 1.5f * std::min(leaderBoard->killStreaks[other], 4);
		if (candidate.isInvincible) score += 40;
		if (candidate.isEvading) score += 8;
		if (type == KING && std::min(std::abs(offset.x), std::abs(offset.z)) < 2.f) score -= 5;
		if (type == ASSASSIN && candidate.movementMode == idle) score -= 3;
		if (type == MAGE && candidate.movementMode == idle) score -= 4;
		if (type == WARRIOR && distance < 10.f) score -= 5;
		if (type != MAGE && distance > 1.f && distance < 28.f &&
			clearShotDistance(actor.currentPos, offset/distance, distance, 1.f, false) + 1.f < distance) score += 7;
		if (score < best) {
			best = score;
			choice = other;
		}
	}
	if (choice < 0) {
		bot.target = -1;
		actor.setDestination(actor.currentPos);
		return;
	}
	const auto& victim = scenePlayers.at(choice);
	const auto destination = victim.currentPos;
	const auto delta = destination - actor.currentPos;
	const float distance = glm::length(delta);
	// Estimate a small lead from observed motion, never the target's next input.
	Point lead(0);
	if (choice == bot.target && time > bot.observedAt && time - bot.observedAt < .6) {
		const auto velocity = (destination - bot.lastSeen) / float(time - bot.observedAt);
		const float speed = glm::length(velocity);
		if (speed > .1f) lead = velocity * std::min(.32f, 4.f / speed);
	}
	bot.target = choice;
	bot.lastSeen = destination;
	bot.observedAt = time;
	if (actor.isInvincible || victim.isInvincible || victim.isEvading || distance < .1f) {
		positionRival(id, destination, hill, true);
		return;
	}

	auto ready = [&](int slot) { return time >= bot.cooldown[slot] && (slot < 2 || !actor.isSilenced); };
	auto commit = [&](int slot, Point aim) {
		if (!ready(slot)) return false;
		auto& base = actor.availableSkills[slot];
		const auto skill = Skill::calculateSkillBasedOnLevel(base, base.level);
		const bool charge = skill.skill_id == CHARGE;
		const bool straight = slot == 1 || charge;
		const auto offset = aim - actor.currentPos;
		const float length = glm::length(offset);
		if (length < .1f) return false;
		const Point direction = offset / length;
		float reach = skill.range;
		if (straight || skill.skill_id == ROYAL_CROSS) {
			reach = clearShotDistance(actor.currentPos, direction, reach, charge ? 1.f : skill.speed, charge);
		}
		if (length > reach + model_radius.at(victim.modelType)) return false;
		if (actor.playerRoot->isInvisible) {
			handlePlayerSkill(id, NULL_POINT, VISIBILITY, skill_map, stats);
			bot.stealthUntil = 0;
		}
		actor.setDestination(actor.currentPos);
		actor.face(direction);
		bot.aim = aim;
		bot.warningEnd = actor.currentPos + direction * reach;
		bot.attack = slot;
		bot.windup = slot == 2 ? 0.46 : 0.55;
		bot.fireAt = time + bot.windup;
		return true;
	};

	switch (type) {
	case MAGE:
		if ((distance < 11 || clustered >= 2) && commit(2, destination)) return;
		if (distance < 28 && commit(3, destination + lead)) return;
		break;
	case ASSASSIN:
		if (!actor.playerRoot->isInvisible && ready(2) && (distance < 10 || (!ready(1) && nearby > 1))) {
			castRivalSkill(id, 2, NULL_POINT);
			positionRival(id, destination, hill, true);
			return;
		}
		if (ready(3) && (distance > 21 || distance < 10)) {
			castRivalSkill(id, 3, NULL_POINT);
			positionRival(id, destination, hill, false);
			return;
		}
		break;
	case WARRIOR:
		if (distance < 7 && commit(2, destination)) return;
		if (distance >= 5 && commit(3, destination + lead*.5f)) return;
		break;
	case KING: {
		const auto predicted = delta + lead;
		const bool horizontal = std::abs(predicted.z) < std::abs(predicted.x);
		const auto axis = horizontal ? Point(predicted.x,0,0) : Point(0,0,predicted.z);
		if (glm::length(predicted-axis) < 2.3f && commit(2, actor.currentPos+axis)) return;
		// Break up a close brawl, or interrupt a Warrior closing the gap.
		const bool pressured = clustered >= 2 || (victim.modelType == WARRIOR && distance < 9);
		if (botSilenceUntil == 0 && pressured && commit(3, destination)) return;
		break;
	}
	default: break;
	}
	if (distance < 24 && commit(1, destination + lead)) return;
	positionRival(id, destination, hill, false);
}

bool ServerScene::meteorLanding(Point& center) const {
	// A match has at most one Mage. Keep its warning continuous from wind-up to impact.
	if (isArena()) {
		for (unsigned id = 0; id < ARENA_SIZE; ++id) {
			if (rivals[id].attack == 3 && scenePlayers.at(id).modelType == MAGE) {
				center = rivals[id].aim;
				return true;
			}
		}
	}
	for (const auto& shot : skills) {
		if (shot.isMeteor) {
			center = Point(shot.currentPos.x, 0, shot.currentPos.z);
			return true;
		}
	}
	return false;
}

void ServerScene::update(int roundNumber)
{
	time += 1.0 / 60;
	if (isPractice()) updatePracticeTarget(roundNumber);
	if (isArena()) {
		for (auto& entry : scenePlayers) {
			if (entry.second.isInvincible && time >= protectedUntil[entry.first])
				setSpawnShield(entry.second, false);
		}
		for (unsigned id = 0; id < ARENA_SIZE; ++id)
			if (isBot(id)) updateRival(id, roundNumber);
	}
	auto skillIter = skills.begin();
	while (skillIter != skills.end()) {
		auto & skill = *skillIter;
		bool remove = skill.outOfRange();
		if (skill.isMeteor) {
			// Resolve the entire disk once, even when an upgraded meteor crosses the ground in one tick.
			remove = skill.landsThisTick();
			if (remove) {
				soundsToPlay.push_back(FIRE_CONE_AOE_AUDIO);
				for (auto& entry : scenePlayers) {
					auto& victim = entry.second;
					if (entry.first != skill.ownerId && playerMetadatas->at(entry.first)->alive &&
						!victim.isEvading && !victim.isInvincible && skill.covers(victim.currentPos)) {
						handlePlayerDeath(victim, skill.ownerId, skill.skillId);
					}
				}
			}
		} else {
			const Point step = skill.direction * skill.speed - Point(0, 3, 0);
			remove = remove || std::any_of(env_objs.begin(), env_objs.end(), [&](Transform* obstacle) {
				return skill.node->isCollided(step, model_radius, serverSceneGraphMap, obstacle, model_boundingbox, true);
			});
		}
		if (remove) {
			serverSceneGraphMap.erase(skill.node->node_id);
			skillRoot->removeChild(skill.node->node_id);
			delete(skill.node);
			skillIter = skills.erase(skillIter);
		}
		else {
			skill.update();
			skillIter++;
		}
	}

	// check for collisions on all alive players
	for (auto& element : scenePlayers) {
		unsigned int player_id = element.first;		

		// get player metadata		
		unordered_map<unsigned int, PlayerMetadata*>::iterator s_it = playerMetadatas->find(player_id);
		PlayerMetadata* player_data = s_it->second;

		// check collision for alive players
		if (player_data->alive)	
		{
			checkAndHandlePlayerCollision(player_id);	
		}

		element.second.update(time);
	}

	// flip charging status when range is reach
	for (auto& element : scenePlayers) {
		auto& character = element.second;
		if (character.modelType == WARRIOR) {
			if (character.warriorIsChargingServer && character.currentPos == character.destination) {
				warriorIsCharging = false;
				character.warriorIsChargingServer = false;
				character.speed = 0.3f;
			}
		}
	}
}

/*
	Player has been hit, handle death...
	'dead_player' is the player that was just hit (duh!)
	'killer_id' is the id of the player that made the kill

	Update each players killstreak/losestreak, assign gold, update leaderboard.
*/
void ServerScene::handlePlayerDeath(ScenePlayer& dead_player, unsigned int killer_id, int skillId)
{
	//logger()->debug("Player {} killed player {}", killer_id, dead_player.player_id);
	// set animation mode on dead player
	dead_player.animationMode = die;
	dead_player.lastKiller = killer_id;
	dead_player.lastSkill = skillId;

	// get dead_players metadata 
	unsigned int dead_player_id = dead_player.player_id;
	unordered_map<unsigned int, PlayerMetadata*>::iterator s_it = playerMetadatas->find(dead_player_id);
	PlayerMetadata* player_data = s_it->second;

	// save dead player current killstreak
	int dead_player_ks = player_data->currKillStreak;	

	// set dead_players status to dead, reset killstreak & increment losestreak
	player_data->alive = false;
	dead_player.setDestination(dead_player.currentPos);
	if (isArena()) {
		rivals[dead_player_id].attack = -1;
		rivals[dead_player_id].respawnAt = time + 3.0;
		logger()->info("FFA: {} defeated {}", playerMetadatas->at(killer_id)->username, player_data->username);
	}
	if (isPractice() && dead_player_id == PRACTICE_TARGET) {
		targetRespawnTime = time + 2.0;
		practiceShot.warning = false;
	}
	player_data->currKillStreak  = 0;
	player_data->currLoseStreak += 1;
	leaderBoard->resetKillStreak(dead_player_id);	// reset kill streak
	leaderBoard->incDeath(dead_player_id);			// inc death count

	// award extra gold for large lose streak
	if (!isPractice() && player_data->currLoseStreak > GOLD_MULTIPLIER) player_data->gold += LOSESTREAK_BONUS;

	// get killers metadata  
	s_it = playerMetadatas->find(killer_id);
	PlayerMetadata* killer_data = s_it->second;

	// award killer gold, increment killstreak & reset losestreak 
	// A cleared drill pays the same whether the player stays or advances.
	if (!isPractice() || leaderBoard->currentKills[killer_id] < PRACTICE_GOAL) killer_data->gold += GOLD;
	killer_data->currKillStreak += 1;
	killer_data->currLoseStreak  = 0;

	// award bonus gold for kilstreak 
	int killstreak_bonus = killer_data->currKillStreak / GOLD_MULTIPLIER;	
	if (!isPractice()) killer_data->gold += GOLD * killstreak_bonus;

	// add killstreak data to list to be serialized to clients
	// killer_id : current killstreak
	if ( killer_data->currKillStreak > 0 && killer_data->currKillStreak % 3 == 0 )
	{ 
		//killer_data->gold += 2;		// extra bonus for every 3
		leaderBoard->curr_killstreaks.push_back(killer_id);
		leaderBoard->curr_killstreaks.push_back(killer_data->currKillStreak);
		leaderBoard->total_killstreaks++;
	}


	// if killer SHUTDOWN dead player they get bonus points
	if ( dead_player_ks >= 3)
	{
		int shutdown_bonus = GOLD * (dead_player_ks / GOLD_MULTIPLIER);
		if (!isPractice()) killer_data->gold += shutdown_bonus;

		// add data to list to be serialized to clients
		// killer id: dead_player id
		leaderBoard->curr_shutdowns.push_back(killer_id);
		leaderBoard->curr_shutdowns.push_back(dead_player_id);
		leaderBoard->total_shutdowns++;
	}

	// award kill to player (global & current rounds leaderboard)
	leaderBoard->awardKillRound(killer_id);
	leaderBoard->awardKillGlobal(killer_id);
	leaderBoard->incKillStreak(killer_id);
	if (isArena() && skillId == CHARGE)
		rivals[killer_id].cooldown[3] = time;

	if (warriorIsCharging && dead_player.modelType == WARRIOR) {
		warriorIsCharging = false;
		dead_player.warriorIsChargingServer = false;
		dead_player.speed = 0.3f;
	}

	// show animation for assassin if they die while invisible
	if (dead_player.modelType == ASSASSIN)
	{
		int node_id = dead_player.root_id;
		serverSceneGraphMap[node_id]->enabled = true;
		serverSceneGraphMap[node_id]->isInvisible = false;
		dead_player.speed = dead_player.default_speed;
	}

	// inc total deathst his tick; update kill map with killer & dead player id
	leaderBoard->deaths_this_tick += 1;				
	leaderBoard->kill_map.push_back(killer_id);
	leaderBoard->kill_map.push_back(dead_player_id);

}


//TODO: Refactoring, moving collision check to player??? Also find radius for various objs.
/* 
	Called for each player on every server tick. 
	playerId is current player we're checking to see if they collided with anything.
	On collisions must handle death accordingly.
*/
void ServerScene::checkAndHandlePlayerCollision(unsigned int playerId) {
	ScenePlayer &player = scenePlayers[playerId];
	const Point forwardVector = player.nextStep();

	// player - projectile hit detection
	for (auto& skill : skills) {
		// don't do hit detection against your own bullets or if the player is evading
		if (skill.isMeteor || skill.ownerId == playerId || player.isEvading || player.isInvincible) {
			continue;
		}

		// collision detected --> handle player death
		else if (player.playerRoot->isCollided(forwardVector + Point(0,3,0), model_radius, serverSceneGraphMap, skill.node, model_boundingbox, false)) {
			handlePlayerDeath(player, skill.ownerId, skill.skillId);
			return;
		}
	}

	if (!navigation.walkable(player.currentPos + forwardVector)) {
		player.setDestination(player.currentPos);
		if (player.warriorIsChargingServer) {
			warriorIsCharging = false;
			player.warriorIsChargingServer = false;
			player.speed = player.default_speed;
		}
	}

	// player - player (only for warrior charge skill lul)
	if (warriorIsCharging && player.modelType == WARRIOR) {
		for (auto& element : scenePlayers ) {
			auto& otherPlayer = element.second;
			if (otherPlayer.modelType == WARRIOR) continue;
			unordered_map<unsigned int, PlayerMetadata*>::iterator s_it = playerMetadatas->find(otherPlayer.player_id);
			PlayerMetadata* player_data = s_it->second;
			if (!player_data->alive) continue;
			if (!otherPlayer.isInvincible && !otherPlayer.isEvading && otherPlayer.playerRoot->isCollided(forwardVector, model_radius, serverSceneGraphMap, player.playerRoot, model_boundingbox, false)) {
				handlePlayerDeath(otherPlayer, player.player_id, CHARGE);
			}	
		}
	}

}

void ServerScene::handlePlayerMovement(unsigned int playerId, glm::vec3 destination)
{
	ScenePlayer &player = scenePlayers[playerId];
	if (!playerMetadatas->at(playerId)->alive || player.warriorIsChargingServer) return;
	auto path = navigation.route(player.currentPos, destination);
	if (path.empty()) logger()->warn("No walkable route from player {}", playerId);
	player.follow(std::move(path));
}


/*
	Create a projectile and add it to the server scene. 
	For cases of non-default projectile like Pyroblast you must specify values x,z.

	x & z: Default values set as arguments, when either is non-default 'finalPoint' will be 
		updated adding x & y to the co-ordinate.
		--> See handlePyroBlast for non-default example
*/
void ServerScene::createSceneProjectile(unsigned int player_id, Point finalPoint, Point initPoint, Skill adjustedSkill,
	float x=DEFAULT_X, float z=DEFAULT_Z)
{
	// modify final point for non default projectile (e.g. Pyroblast)
	if (x != DEFAULT_X || z != DEFAULT_Z) {
		finalPoint = initPoint + Point(x, 0.0f, z);
	} else {
		auto& shooter = scenePlayers.at(player_id);
		shooter.animationMode = projectile;
		shooter.face(finalPoint - initPoint);
		shooter.aimUntil = time + CAST_RELEASE_SECONDS;
	}
	initPoint = initPoint + Point({ 0, 3, 0 });
	finalPoint = finalPoint + Point({0, 3, 0 });
	nodeIdCounter++;
	SceneProjectile proj = SceneProjectile(nodeIdCounter, player_id, initPoint, finalPoint, skillRoot, adjustedSkill.speed, adjustedSkill.range);
	proj.skillId = adjustedSkill.skill_id;
	serverSceneGraphMap.insert({ nodeIdCounter, proj.node });
	skills.push_back(proj);
}


/*
	Handle Mage's pyroblast by creating projectiles in a circular motion around the player.
*/
void ServerScene::handlePyroBlast(unsigned int player_id, Point finalPoint, Point initPoint, Skill adjustedSkill)
{

	for (float z = -1; z < 2; z++) {
		for (float x = -1; x < 2; x++) {
			if (x == 0 && z == 0) continue;		// only shoot left and right from center

			// create projectile; check if want to make more for this coordinate
			createSceneProjectile(player_id, finalPoint, initPoint, adjustedSkill, x, z);
			if ((x == 0) && (abs(z) == 1)) // +/- 0.5 to x-axis
			{
				createSceneProjectile(player_id, finalPoint, initPoint, adjustedSkill, x - 0.5, z);
				createSceneProjectile(player_id, finalPoint, initPoint, adjustedSkill, x + 0.5, z);
			}
			else if (z == 0 && (abs(x) == 1)) // +/- 0.5 to z-axis
			{
				createSceneProjectile(player_id, finalPoint, initPoint, adjustedSkill, x, z - 0.5);
				createSceneProjectile(player_id, finalPoint, initPoint, adjustedSkill, x, z + 0.5);
			}
		}

	}

}


/*
	Handle Warriors's whirlwind by creating projectiles in a circular motion around the player.

	NOTE: Currently just delegates to handlePyroBlast incase we decide to have different logic. 
*/
void ServerScene::handleWhirlWind(unsigned int player_id, Point finalPoint, Point initPoint, Skill adjustedSkill)
{
	handlePyroBlast(player_id, finalPoint, initPoint, adjustedSkill);
}


/*
	Handle King's royal cross by creating projectiles towards the top/bottom & sides of player.
*/
void ServerScene::handleRoyalCross(unsigned int player_id, Point finalPoint, Point initPoint, Skill adjustedSkill)
{
	for (float z = -1; z < 2; z++) {
		for (float x = -1; x < 2; x++) {

			if (abs(z) == 1 && x == 0) {	  // shoot up & down
				createSceneProjectile(player_id, finalPoint, initPoint, adjustedSkill, x, z);
			}

			else if (abs(x) == 1 && z == 0) { // shoot left & right
				createSceneProjectile(player_id, finalPoint, initPoint, adjustedSkill, x, z);
			}

		}
	}

}


/*
	Handle incoming player skill received from client's incoming packet. Match skill_id and handle skill accordingly.
*/
void ServerScene::handlePlayerSkill(unsigned int player_id, Point finalPoint,
	int skill_id, unordered_map<unsigned int, Skill> *skill_map, PlayerMetadata* playerMetadata)
{
	// special case of unsilence
	if (skill_id == UNSILENCE) {
		botSilenceUntil = 0;
		//logger()->debug("everyone is unsilenced");
		for (auto& element : scenePlayers) {
			auto& player_id = element.first;
			auto& player = element.second;
			// setting server state of silencing for collision detection purposes
			player.isSilenced = false;
			(*playerMetadatas)[player_id]->silenced = false;
			// DELETE SILENCE MODEL
			auto & childs = player.playerRoot->children_ids;

			auto childIter = childs.begin();
			while (childIter != childs.end()){
				auto & child_id = *childIter;
				auto silenceNode = serverSceneGraphMap[child_id];
				auto mids = silenceNode->model_ids;
				if (mids.find(300) != mids.end()) {
					serverSceneGraphMap.erase(child_id);
					player.playerRoot->removeChild(child_id);
					delete(silenceNode);
					break;
				}
				else {
					childIter++;
				}
			}
		}
		return;
	}

	if (skill_id == END_SILENCE_HEMISPHERE) {
		// DELETE HEMISPEHRE
		for (auto& element : scenePlayers) {
			auto& player = element.second;
			auto & childs = player.playerRoot->children_ids;

			auto childIter = childs.begin();
			while (childIter != childs.end()) {
				auto & child_id = *childIter;
				auto silenceNode = serverSceneGraphMap[child_id];
				auto mids = silenceNode->model_ids;
				if (mids.find(301) != mids.end()) {
					serverSceneGraphMap.erase(child_id);
					player.playerRoot->removeChild(child_id);
					delete(silenceNode);
					break;
				}
				else {
					childIter++;
				}
			}
		}
		return;
	}

	// special case of undoing invisibility
	if (skill_id == VISIBILITY) {
		int node_id = scenePlayers[player_id].root_id;
		serverSceneGraphMap[node_id]->enabled = true;
		serverSceneGraphMap[node_id]->isInvisible = false;
		return;
	}

	// special case of undoing sprint
	if (skill_id == UNSPRINT) {
		auto &assassin = scenePlayers[player_id];
		assassin.speed = assassin.default_speed; // tweak values later
		return;
	}

	// special case of unevade
	if (skill_id == UNEVADE) {
		//logger()->debug("{} player stopped evading!", playerMetadata->username);
		auto &player = scenePlayers[player_id];
		player.isEvading = false;
		serverSceneGraphMap[player.root_id]->isEvading = false;
		return;
	}

	if (skill_id == VULNERABLE) {
		if (!isArena()) setSpawnShield(scenePlayers.at(player_id), false);
		return;
	}

	// Timed state cleanup above must still run during death and charge.
	if (!playerMetadata->alive || scenePlayers.at(player_id).warriorIsChargingServer) return;
	// don't handle class skills if the player is silenced
	if (scenePlayers[player_id].isSilenced) {
		if (skill_id != PROJECTILE && skill_id != EVADE && skill_id != ASSASSIN_PROJECTILE) {
			return;
		}
	}
	// get skill & adjust accordinglyt o level
	auto& skillsForPlayer = scenePlayers.at(player_id).availableSkills;
	auto base = std::find_if(skillsForPlayer.begin(), skillsForPlayer.end(),
		[skill_id](const Skill& skill) { return skill.skill_id == skill_id; });
	if (base == skillsForPlayer.end()) {
		logger()->warn("Player {} cannot cast skill {}", player_id, skill_id);
		return;
	}
	Skill adjustedSkill = Skill::calculateSkillBasedOnLevel(*base, base->level);
	Point initPoint = scenePlayers[player_id].currentPos;
	if ((skill_id == CHARGE || skill_id == PROJECTILE || skill_id == ASSASSIN_PROJECTILE) &&
		glm::distance(initPoint, finalPoint) < 0.001f) return;
	// Track human casts too: a replacement bot inherits cooldowns and effect expiry.
	auto& bot = rivals[player_id];
	bot.cooldown[base - skillsForPlayer.begin()] = time + adjustedSkill.cooldown / 1000.0;
	const double expires = time + adjustedSkill.duration / 1000.0;
	switch (skill_id) {
	case EVADE: bot.evadeUntil = expires; break;
	case INVISIBILITY:
		bot.stealthUntil = expires;
		bot.thinkAt = time + .75;
		break;
	case SPRINT: bot.sprintUntil = expires; break;
	case SUBJUGATION: botSilenceUntil = expires; break;
	}
	if (isArena() && skill_id != EVADE && skill_id != SPRINT && skill_id != INVISIBILITY)
		setSpawnShield(scenePlayers.at(player_id), false);
	feedback.casts[player_id] = skill_id;
	skill_id = (skill_id % 10 == 1) ? 1 : skill_id;		// check if projectile; update skill_id if true
	switch (skill_id)
	{
		case EVADE: 
		{
			//logger()->debug("{} player is evading!", playerMetadata->username);
			auto &player = scenePlayers[player_id];
			player.isEvading = true;
			player.animationMode = evade;
			serverSceneGraphMap[player.root_id]->isEvading = true;
			break;
		}
		case PROJECTILE:
		{
			createSceneProjectile(player_id, finalPoint, initPoint, adjustedSkill);
			break;
		}
		case PYROBLAST:
		{
			// set animation mode so everyone can see you're pyroblasting
			scenePlayers[player_id].animationMode = skill_1;
			handlePyroBlast(player_id, finalPoint, initPoint, adjustedSkill);
			soundsToPlay.push_back(FIRE_AOE_AUDIO);
			break;
		}
		case DRAGONS_BREATH:
		{
			
			// set animation mode so everyone can see your dragon breath state
			auto& mage = scenePlayers.at(player_id);
			mage.animationMode = skill_2;
			mage.face(finalPoint - initPoint);
			mage.aimUntil = time + CAST_RELEASE_SECONDS;
			nodeIdCounter++;
			auto new_initPoint = finalPoint + glm::vec3({ 0.0f, 30.0f, 0.0f });
			SceneProjectile dirAOE = SceneProjectile(nodeIdCounter, player_id, new_initPoint, finalPoint, skillRoot, adjustedSkill.speed, adjustedSkill.range);
			dirAOE.isMeteor = true;
			dirAOE.skillId = skill_id;
			dirAOE.node->scale = glm::scale(glm::mat4(1.0f), Point(0.45f));
			serverSceneGraphMap.insert({ nodeIdCounter, dirAOE.node });
			skills.push_back(dirAOE);
			break;
		}
		case WHIRLWIND:
			// set animation mode
			scenePlayers[player_id].animationMode = skill_1;
			handleWhirlWind(player_id, finalPoint, initPoint, adjustedSkill);
			soundsToPlay.push_back(WARRIOR_SLAM_AOE_AUDIO);
			break;
		case ROYAL_CROSS:
			// set animation mode
			scenePlayers[player_id].animationMode = skill_1;
			handleRoyalCross(player_id, finalPoint, initPoint, adjustedSkill);
			soundsToPlay.push_back(KING_AOE_AUDIO);
			break;
		case INVISIBILITY:
		{
			// client must send another skill packet after duration is over.
			int node_id = scenePlayers[player_id].root_id;
			serverSceneGraphMap[node_id]->enabled = false;
			serverSceneGraphMap[node_id]->isInvisible = true;
			break;
		}
		case SPRINT: 
		{
			auto &assassin = scenePlayers[player_id];
			assassin.speed = assassin.default_speed * 1.5; // twice as fast, tweak values later
			break;
		}
		case SUBJUGATION:
		{
			// TODO: delay this skill by a bit to let animations/particle fx to play
			// and then do hitbox calculations

			// set animation mode
			scenePlayers[player_id].animationMode = skill_2;
			auto& king = scenePlayers[player_id];

			// grab all players who are in the range of the skill.
			for (auto& player : scenePlayers) {
				// you can't silence yourself && players that are evading
				if (player.second.isEvading || player.second.isInvincible || !playerMetadatas->find(player.first)->second->alive) {
					continue;
				}

				if (player_id == player.first || player.second.isSilenced) continue;
				if (glm::length(king.currentPos - player.second.currentPos) <= adjustedSkill.range) {
					player.second.isSilenced = true;

					unordered_map<unsigned int, PlayerMetadata*>::iterator p_it = playerMetadatas->find(player.first);
					PlayerMetadata* player_meta = p_it->second;
					player_meta->silenced = true;

					if (player.second.modelType == ASSASSIN) {
						serverSceneGraphMap[player.second.root_id]->enabled = true;
						serverSceneGraphMap[player.second.root_id]->isInvisible = false;
						player.second.speed = player.second.default_speed;
					}

					nodeIdCounter++;
					
					auto silenceNode = new Transform(nodeIdCounter, glm::translate(glm::mat4(1.0f), player.second.currentPos+Point(0.00f, 10.0f, 0.00f)),
						glm::rotate(glm::mat4(1.0f), 0 / 180.f * glm::pi<float>(), glm::vec3(1, 0, 0)),
						glm::scale(glm::mat4(1.0f), Point(2.0f))
					);

					silenceNode->M = glm::inverse(player.second.playerRoot->M) * (silenceNode->M);
					//TODO: CHANGE THIS, IT'S HARD CODED
					silenceNode->model_ids.insert(300);

					player.second.playerRoot->addChild(nodeIdCounter);
					serverSceneGraphMap.insert({ nodeIdCounter, silenceNode });
					//logger()->debug("Player {} (model: {}) was silenced", player.first, player.second.modelType);
				}
			}
			soundsToPlay.push_back(KING_SILENCE_AUDIO);
			break;
		}
		case CHARGE:
		{
			auto& warrior = scenePlayers[player_id];
			warrior.warriorIsChargingServer = true;
			warriorIsCharging = true;
			warrior.speed = 1.0f;	//TODO: change to from json
			auto direction = glm::normalize(finalPoint - initPoint);
			auto finalLocation = initPoint + (adjustedSkill.range * direction);
			warrior.setDestination(finalLocation);
			soundsToPlay.push_back(WARRIOR_CHARGE_AUDIO);
			break;
		}
		default:
		{
			logger()->error("Skill_id {} not found!", skill_id);
			break;
		}

	}
} 


Point ServerScene::chooseRespawn(unsigned id)
{
	if (isPractice()) return spawn_loc.at(id);
	auto candidates = respawnSites;

	// Prefer distant sites, but use the entire valid pool immediately if all are occupied.
	const auto nearby = std::partition(candidates.begin(), candidates.end(), [&](Point site) {
		return std::none_of(scenePlayers.begin(), scenePlayers.end(), [&](const auto& entry) {
			return entry.first != id && playerMetadatas->at(entry.first)->alive &&
				glm::distance(site, entry.second.currentPos) < rivalDistance;
		});
	});
	if (nearby != candidates.begin()) candidates.erase(nearby, candidates.end());

	std::shuffle(candidates.begin(), candidates.end(), respawnRandom);
	Point safest = candidates.front();
	float bestClearance = -1;
	for (const auto& site : candidates) {
		float clearance = std::numeric_limits<float>::infinity();
		for (const auto& shot : skills) {
			if (shot.ownerId == id) continue;
			const Point offset = site + Point(0, 3, 0) - shot.currentPos;
			const float remaining = std::max(0.f, shot.range - glm::distance(shot.initPos, shot.currentPos));
			const float along = glm::clamp(glm::dot(offset, shot.direction), 0.f, remaining);
			const float distance = shot.isMeteor ? glm::length(glm::vec2(offset.x, offset.z))
				: glm::length(offset - along * shot.direction);
			clearance = std::min(clearance, distance);
		}
		if (clearance > bestClearance) {
			safest = site;
			bestClearance = clearance;
			if (clearance >= METEOR_RADIUS + 2.f) break;
		}
	}
	return safest;
}

void ServerScene::handlePlayerRespawn(unsigned int client_id)
{
	auto& metadata = *playerMetadatas->at(client_id);
	if (metadata.alive) return;
	auto& player = scenePlayers.at(client_id);
	const Point target = chooseRespawn(client_id);
	rivals[client_id] = Rival{};
	rivals[client_id].thinkAt = time + 1.0;
	metadata.alive = true;
	player.playerRoot->translation = glm::translate(glm::mat4(1.0f), target);
	player.currentPos = target;
	player.setDestination(target);
	player.playerRoot->update();
	player.animationMode = spawn;
	setSpawnShield(player, true);
}


Transform * ServerScene::getRoot() {
	return root;
}
