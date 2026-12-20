#include "ScenePlayer.h"

ScenePlayer::ScenePlayer(unsigned int playerId, unsigned int playerRootId, ArcheType modelType, Transform * playerRoot, ServerScene * serverScene) {
	this->player_id = playerId;
	this->root_id = playerRootId;
	this->modelType = modelType;
	this->playerRoot = playerRoot;
	this->destination = this->currentPos = { playerRoot->translation[3][0], playerRoot->translation[3][1], playerRoot->translation[3][2] };
	this->action_state = ACTION_MOVEMENT;
	this->isSilenced = false;
	this->isEvading = false;
	this->serverScene = serverScene;
	for (auto id : serverScene->archetype_skillset->at(modelType))
		availableSkills.push_back(serverScene->skill_map->at(id));
}

Point ScenePlayer::nextStep() const {
	const Point delta = destination - currentPos;
	const float distance = glm::length(delta);
	return distance <= speed ? delta : delta * (speed / distance);
}

void ScenePlayer::face(Point direction) {
	if (direction.x == 0 && direction.z == 0) return;
	playerRoot->rotation = glm::rotate(glm::mat4(1.0f), atan2f(direction.x, direction.z), Point(0, 1, 0));
}

void ScenePlayer::move(double now) {
	const Point step = nextStep();
	if (glm::length(step) > 0.0001f) {
		if (now >= aimUntil || warriorIsChargingServer || isEvading) face(step);
		currentPos += step;
		playerRoot->translation = glm::translate(glm::mat4(1), currentPos);
		movementMode = run;
		if (glm::distance(currentPos, destination) < 0.001f && !waypoints.empty()) {
			destination = waypoints.back();
			waypoints.pop_back();
		}
	}
	else {
		if (modelType == WARRIOR && warriorIsChargingServer) {
			serverScene->warriorIsCharging = false;
			warriorIsChargingServer = false;
			speed = 0.3f; // hardcoding bs
		}
		movementMode = idle;
	}
}

void ScenePlayer::setDestination(glm::vec3 newDest) {
	waypoints.clear();
	destination = newDest;
}

void ScenePlayer::follow(std::vector<Point> path) {
	while (!path.empty() && glm::distance(path.back(), currentPos) < 0.001f) path.pop_back();
	if (path.empty()) {
		setDestination(currentPos);
	} else {
		destination = path.back();
		path.pop_back();
		waypoints = std::move(path);
	}
	acceptedGoal = waypoints.empty() ? destination : waypoints.front();
	++moveSequence;
}

void ScenePlayer::update(double now) {
	move(now);
	playerRoot->update();
}
