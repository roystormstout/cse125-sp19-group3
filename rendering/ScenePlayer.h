#ifndef _PLAYER_H_
#define _PLAYER_H_

#include "Cube.h"
#include "Model.h"
#include "Transform.h"
#include "../networking/KillStreak/CoreTypes.hpp"
#include "../networking/KillStreak/PlayerData.hpp"
#include "../rendering/ServerScene.h"




// typedef enum {HUMAN_MODEL, MAGE_MODEL, WARRIOR_MODEL, ASSASIN_MODEL} MODEL_TYPE;
typedef enum {ACTION_MOVEMENT, ACTION_DIRECTIONAL_SKILL} ACTION_STATE;		// client moving or in projectile mode? 

class ServerScene;

class ScenePlayer {
public:
	ScenePlayer() {};
	ScenePlayer(unsigned int playerId, unsigned int playerRootId, ArcheType modelType, Transform * playerRoot, ServerScene * serverScene);
	~ScenePlayer() {};

	void move(double now);
	void face(Point direction);
	void setDestination(glm::vec3 newDest);
	void follow(std::vector<Point> path);
	Point nextStep() const;
	void update(double now);
	unsigned int player_id;
	unsigned int root_id;

	int movementMode = idle;
	int animationMode = -1;
	ArcheType modelType;
	Transform * playerRoot;
	ServerScene * serverScene = NULL;
	//Model * model;
	glm::vec3 destination = glm::vec3(0.0f);
	std::vector<Point> waypoints;
	unsigned moveSequence = 0;
	Point acceptedGoal{0};
	int lastKiller = -1;
	int lastSkill = -1;
	glm::vec3 currentPos = glm::vec3(0.0f);
	double aimUntil = 0;
	float speed = 0.3f;
	float default_speed = 0.3f;
	ACTION_STATE action_state = ACTION_MOVEMENT;
	bool isPrepProjectile = false;
	bool isSilenced = false;
	bool isAlive = true;
	bool isEvading = false;
	bool isInvincible = false;
	bool warriorIsChargingServer = false;
	int gold = 0;
	int amount_invested = 0;
	ArcheType player_invested_in = NONE;
	vector<Skill> availableSkills;

};

#endif