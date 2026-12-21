#include "logger.hpp"
#include "ServerGame.hpp"
#include "ServerNetwork.hpp"
#include "PlayerData.hpp"
#include "CoreTypes.hpp"
#include <string>
#include <windows.h>

#define KILL_PHASE			 0 
#define PREP_PHASE			 1
#define END_GAME_PHASE		 2

using namespace std;


/*
	Parse data from config file for server. Then initialize 
	server network (create socket) and initialize data.
*/
ServerGame::ServerGame(string host, string port, double tick_rate) 
{
	this->tick_rate = tick_rate;

	// initialize maps
	skill_map		    = new unordered_map<unsigned int, Skill>();
	selected_characters = new unordered_map<ArcheType, int>();
	playerMetadatas     = new unordered_map<unsigned int, PlayerMetadata*>();
	archetype_skillset  = new unordered_map<ArcheType, vector<unsigned int>>();

	archetypes = vector<int>(GAME_SIZE);
	usernames = vector<string>(GAME_SIZE);

	// initialize global skill map; load skills from config into skills maps
	readMetaDataForSkills();	

	leaderBoard = new LeaderBoard();
	scene		= new ServerScene(leaderBoard, playerMetadatas, skill_map, archetype_skillset);
	network		= new ServerNetwork(host.c_str(), port.c_str());

	kingsOfTheHill = vector<int>(GAME_SIZE, 0);

}


bool ServerGame::sendRoster() {
	const auto packet = createServerPacket(ROOM_STATE, sizeof(lobby), reinterpret_cast<char*>(&lobby));
	for (int id = 0; id < clientCount(); ++id)
		if (humans[id] && !network->sendToClient(id, packet)) return false;
	return true;
}

bool ServerGame::game_match() {
	bool hadPlayers = false;
	for (;;) {
		if (stopping()) return false;
		bool changed = false;
		int startRequest = -1;
		for (int id = 0; id < clientCount(); ++id) {
			auto& slot = lobby.slots[id];
			ClientInputPacket packet;
			if (network->receivePacket(id, packet)) {
				if (!humans[id]) {
					if (packet.inputType != INIT_CONN || packet.skill_id != PROTOCOL_VERSION) {
						network->sendToClient(id, createServerPacket(WRONG_VERSION, 0, nullptr));
						network->closeClientSocket(id);
						continue;
					}
					humans.set(id);
					slot.connected = true;
					if (lobby.host < 0) lobby.host = id;
					network->sendToClient(id, createServerPacket(WELCOME, sizeof(id), reinterpret_cast<char*>(&id)));
					hadPlayers = changed = true;
				} else if (packet.inputType == CHAR_SELECT && slot.type == NONE) {
					if (packet.skill_id < MAGE || packet.skill_id > KING || packet.size < 1 ||
						packet.size >= USERNAME_BYTES || !std::all_of(packet.data, packet.data + packet.size,
							[](char c) { return c >= 32 && c <= 126; })) {
						logger()->warn("Invalid selection from player {}", id);
						network->closeClientSocket(id);
					} else {
						const auto type = static_cast<ArcheType>(packet.skill_id);
						if (selected_characters->count(type)) {
							network->sendToClient(id, createServerPacket(CLASS_TAKEN, 0, nullptr));
						} else {
							(*selected_characters)[type] = id;
							slot.type = type;
							memcpy(slot.name, packet.data, packet.size);
							changed = true;
						}
					}
				} else if (packet.inputType == UNREADY && slot.type != NONE) {
					selected_characters->erase(slot.type);
					slot.type = NONE;
					memset(slot.name, 0, sizeof(slot.name));
					changed = true;
				} else if (packet.inputType == START_GAME_INFO && id == lobby.host) {
					startRequest = id;
				}
			}
			if (!humans[id] && network->connected(id) && network->handshakeExpired(id))
				network->closeClientSocket(id);
			if (humans[id] && !network->connected(id)) {
				selected_characters->erase(slot.type);
				slot = LobbySlot{};
				humans.reset(id);
				if (id == lobby.host) lobby.host = -1;
				changed = true;
			}
		}
		if (hadPlayers && humans.none()) return false;
		if (lobby.host < 0) {
			for (int id = 0; id < clientCount(); ++id)
				if (humans[id]) { lobby.host = id; break; }
		}
		// Reconcile failed sends before reusing any slot or starting the match.
		if ((changed || startRequest >= 0) && !sendRoster()) continue;
		if (lobby.canStart() && (isLocalMatch() || startRequest == lobby.host)) break;
		network->acceptPending(true);
		Sleep(10);
	}

	for (int id = 0; id < GAME_SIZE; ++id) {
		if (!humans[id]) {
			network->closeClientSocket(id);
			continue;
		}
		const auto& slot = lobby.slots[id];
		(*playerMetadatas)[id] = new PlayerMetadata(id, slot.name, slot.type, skill_map, archetype_skillset);
	}
	if (isPractice()) {
		// Animation state is keyed by class, so the target needs its own model.
		const auto type = playerMetadatas->at(0)->type == WARRIOR ? MAGE : WARRIOR;
		(*playerMetadatas)[PRACTICE_TARGET] = new PlayerMetadata(
			PRACTICE_TARGET, "Target", type, skill_map, archetype_skillset);
		(*selected_characters)[type] = PRACTICE_TARGET;
	}
	if (isArena()) {
		const char* names[] = {"Ember", "Shade", "Flint", "Crown"};
		int id = 0;
		for (auto type : {MAGE, ASSASSIN, WARRIOR, KING}) {
			if (selected_characters->count(type)) continue;
			while (humans.test(id)) ++id;
			const string name = (isLocalMatch() ? string() : "AI ") + names[type-MAGE];
			(*playerMetadatas)[id] = new PlayerMetadata(id, name, type, skill_map, archetype_skillset);
			(*selected_characters)[type] = id++;
		}
	}
	for (int id = 0; id < GAME_SIZE; ++id) {
		const auto player = playerMetadatas->at(id);
		usernames[id] = player->username;
		archetypes[id] = player->type;
		scene->addPlayer(id, player->type);
		if (isArena() && (!humans[id] || spectating())) scene->enableBot(id);
	}

	scene->initEnv();
	for (unsigned id = 0; id < GAME_SIZE; ++id)
		if (humans[id]) network->sendToClient(id, createInitScenePacket(id, scene->scenePlayers.at(id).root_id));
	return true;
}

void ServerGame::pollPlayers() {
	if (!isLocalMatch()) network->acceptPending(false);
	for (unsigned id = 0; id < GAME_SIZE; ++id) {
		if (!humans[id]) continue;
		ClientInputPacket packet;
		for (int i = 0; i < 32 && network->receivePacket(id, packet); ++i)
			inputs[id].push(packet);
		if (network->connected(id)) continue;
		humans.reset(id);
		readyClients.reset(id);
		// A final shop update may have arrived just before the socket closed.
		if (!isLocalMatch()) {
			scene->enableBot(id);
			network->broadcastSend(createServerPacket(BOT_TAKEOVER, sizeof(id), reinterpret_cast<char*>(&id)));
		}
	}
}


void ServerGame::launch() {
	auto log = logger();

	// launch lobby; accept players until game full
	log->info("MT: Game server live - Launching lobby!");
	if (!game_match()) return;

	// GAME START *************************************************

	double ns = 1000000000.0 / tick_rate;
	double delta = 0;
	auto lastTime = Clock::now();
	
	int current_phase = KILL_PHASE;
	deadline = chrono::steady_clock::now() + chrono::seconds(combatSeconds(round_number));

	log->info("Server is about to enter game loop!");
	// GAME LOOP
	while (current_phase != END_GAME_PHASE && !stopping()) {
		auto now = Clock::now();
		dsec ds = now - lastTime;
		nanoseconds duration = chrono::duration_cast<nanoseconds>(ds);
		delta += (duration.count() / ns);
		lastTime = now;

		if (delta < 1) Sleep(1);
		while (delta >= 1 && current_phase != END_GAME_PHASE) {
			delta--;
			if (stopping()) return;
			pollPlayers();
			if (humans.none()) return;
			current_phase = current_phase == KILL_PHASE ? updateKillPhase() : updatePreparePhase();
		}
	}
}


/*
	Checks if any players are on the hill and awards gold for those there
	long enough.
*/
void ServerGame::handleKingOfTheHill()
{
	// iterate over all scene players checking location
	unordered_map<unsigned int, ScenePlayer>::iterator s_it = scene->scenePlayers.begin();
	while (s_it != scene->scenePlayers.end())
	{
		int curr_id = s_it->first;
		const auto& curr_player = s_it->second;

		// get current position 
		const float x_pos = curr_player.currentPos.x;
		const float z_pos = curr_player.currentPos.z;

		// player on the hill! --> award points!
		if (playerMetadatas->at(curr_id)->alive && x_pos <= HILL_RIGHT && x_pos >= HILL_LEFT &&
			z_pos <= HILL_BOTTOM && z_pos >= HILL_TOP)
		{
			kingsOfTheHill[curr_id] += 1;
		}
		// player not on hill; reset points!
		else	
		{
			kingsOfTheHill[curr_id] = 0;
		}

		s_it++;
	}

	// check if anyone has been KOTH long enough --> award gold!
	for (int curr_id = 0; curr_id < kingsOfTheHill.size(); curr_id++)
	{
		// award 1 gold per second on the hill
		if (kingsOfTheHill[curr_id] > 0 && kingsOfTheHill[curr_id] % 60 == 0)
		{
			unordered_map<unsigned int, PlayerMetadata*>::iterator p_it = playerMetadatas->find(curr_id);
			PlayerMetadata* player_meta = p_it->second;
			player_meta->gold += KOTH_GOLD;
		}
	}

}


int ServerGame::updateKillPhase() {
	auto log = logger();
	scene->soundsToPlay.clear();
	scene->feedback = CombatFeedback{};

	// Online clients display the clock; only the server ends combat.
	for (unsigned id = 0; id < GAME_SIZE; ++id) {
		auto& packets = inputs[id];
		if (!humans[id]) {
			packets = {};
			continue;
		}
		while (!packets.empty()) {
			const auto& packet = packets.front();
			if (packet.inputType == END_KILL_PHASE) {
				if (isLocalMatch()) readyClients.set(id);
			} else if (readyClients.none()) handleClientInputPacket(packet, id);
			packets.pop();
		}
	}
	if (isLocalMatch() ? readyClients == humans : chrono::steady_clock::now() >= deadline) {
		readyClients.reset();
		if (!isPractice() && round_number > 1)
			calculateRoundInvestment(leaderBoard->getRoundWinner(selected_characters));
		leaderBoard->awardRoundPoints(round_number);
		if (spectating() || round_number == TOTAL_ROUNDS) {
			network->broadcastSend(createStartEndPhasePacket());
			return END_GAME_PHASE;
		}
		++round_number;
		network->broadcastSend(createStartPrepPhasePacket());
		deadline = chrono::steady_clock::now() + chrono::seconds(PREPHASE_TIME);
		return PREP_PHASE;
	}

	scene->update(round_number);

	// KOTH rounds 3 & 4
	if (!isPractice() && (round_number == 3 || round_number == 4)) handleKingOfTheHill();

	// Serialize scene graph & leaderboard -> send packet to clients
	ServerInputPacket serverTickPacket = createServerTickPacket();

	// send packet to each client; update packet if they died this tick
	for (unsigned client_id = 0; client_id < GAME_SIZE; ++client_id)
	{
		if (!humans[client_id]) continue;
		PlayerMetadata* player_meta = playerMetadatas->at(client_id);
		
		// make copy of server tick packet
		auto next_packet = serverTickPacket;

		char * temp_data = next_packet.data;

		// set first byte of data to players dead/alive state
		memcpy(temp_data, &player_meta->alive, sizeof(bool));
		temp_data += sizeof(bool);

		// set client gold after first byte
		memcpy(temp_data, &player_meta->gold, sizeof(int));
		temp_data += sizeof(int);

		// set first byte of data to silenced
		memcpy(temp_data, &player_meta->silenced, sizeof(bool));
		temp_data += sizeof(bool);

		auto feedback = scene->feedback;
		const auto& actor = scene->scenePlayers.at(client_id);
		feedback.goal = actor.acceptedGoal;
		feedback.moveSequence = actor.moveSequence;
		feedback.killer = actor.lastKiller;
		feedback.skill = actor.lastSkill;
		if (next_packet.size + sizeof(feedback) <= sizeof(next_packet.data)) {
			memcpy(next_packet.data + next_packet.size, &feedback, sizeof(feedback));
			next_packet.size += sizeof(feedback);
		} else {
			log->error("Server tick has no space for combat feedback");
		}
		network->sendToClient(client_id, next_packet);
	}

	return KILL_PHASE;	// kill phase not over
}


/*
	-- Return next phase next server tick should be on.
*/
int ServerGame::updatePreparePhase() {
	auto log = logger();
	for (unsigned id = 0; id < GAME_SIZE; ++id) {
		ClientInputQueue packets;
		packets.swap(inputs[id]);
		while (!packets.empty() && !readyClients.test(id)) {
			const auto packet = packets.front();
			packets.pop();
			if (packet.inputType != END_PREP_PHASE && packet.inputType != SHOP_UPDATE) continue;
			if (packet.size != sizeof(ShopState)) {
				log->error("Unexpected shop packet for player {}", id);
				continue;
			}
			ShopState update;
			memcpy(&update, packet.data, sizeof(update));
			if (update.round != round_number) continue;
			if (update.gold < 0 || update.stake < 0 ||
				(update.stake && (update.pick < MAGE || update.pick > KING)) ||
				any_of(begin(update.levels), end(update.levels), [](unsigned level) { return level < 1 || level > 3; })) {
				log->warn("Invalid shop selection for player {}", id);
				continue;
			}
			shop[id] = update;
			if (packet.inputType == END_PREP_PHASE && humans[id]) readyClients.set(id);
		}
	}
	if (readyClients != humans && (isLocalMatch() || chrono::steady_clock::now() < deadline)) return PREP_PHASE;
	// Commit only the latest snapshot once, including purchases made before a timeout or disconnect.
	for (int id = 0; id < GAME_SIZE; ++id) {
		auto& metadata = *playerMetadatas->at(id);
		auto& player = scene->scenePlayers.at(id);
		const auto& order = shop[id];
		metadata.gold = order.gold;
		for (size_t i = 0; i < player.availableSkills.size(); ++i) {
			auto& skill = player.availableSkills[i];
			metadata.skillLevels.at(skill.skill_id) = skill.level = order.levels[i];
		}
		player.amount_invested = order.stake;
		player.player_invested_in = order.pick;
		leaderBoard->currPoints[id] += order.purchasedPoints;
	}
	readyClients.reset();
	resetValuesPreKillPhase();
	auto start = createStartKillPhasePacket();
	start.size += sizeof(ShopState);
	for (int id = 0; id < GAME_SIZE; ++id) {
		if (!humans[id]) continue;
		memcpy(start.data + start.size - sizeof(ShopState), &shop[id], sizeof(ShopState));
		network->sendToClient(id, start);
	}
	deadline = chrono::steady_clock::now() + chrono::seconds(combatSeconds(round_number));
	return KILL_PHASE;
}

/*
	Calculate prior investments after each rounds kill phase.
	Player investments already mapped, check results and update
	winners gold by doubling origin investment.
*/
void ServerGame::calculateRoundInvestment(vector<ArcheType> round_winners)
{
	// iterate over all scene players
	unordered_map<unsigned int, ScenePlayer>::iterator s_it = scene->scenePlayers.begin();
	while (s_it != scene->scenePlayers.end())
	{
		// get client id & corresponding scene player
		unsigned int client_id = s_it->first;
		auto& curr_player = s_it->second;

		// check if player invested in a winner
		for (int i = 0; i < round_winners.size(); i++)
		{
			// bet on a winner! update gold in playerMetaData
			if (round_winners[i] == curr_player.player_invested_in)
			{
				unordered_map<unsigned int, PlayerMetadata*>::iterator s_it = playerMetadatas->find(client_id);
				PlayerMetadata* player_meta = s_it->second;
				player_meta->gold += (curr_player.amount_invested * 2);
				logger()->debug("Client {} bet on a winner!", client_id);
			}
		}

		// reset investment
		curr_player.player_invested_in = NONE;
		curr_player.amount_invested = 0;

		s_it++;
	}
}



/*
	Reset/update all values on server at end of prep phase before next kill phase.
*/
void ServerGame::resetValuesPreKillPhase()
{
	// reset corresponding leaderboard data 
	std::fill(leaderBoard->killStreaks.begin(),   leaderBoard->killStreaks.end(), 0);
	std::fill(leaderBoard->currentKills.begin(),  leaderBoard->currentKills.end(), 0);
	std::fill(leaderBoard->currentDeaths.begin(), leaderBoard->currentDeaths.end(), 0);

	// reset global killstreak/shutdown
	leaderBoard->curr_killstreaks.clear();
	leaderBoard->curr_shutdowns.clear();
	leaderBoard->kill_map.clear();

	//  reset all player personal killstreaks & losestreaks 
	unordered_map<unsigned int, PlayerMetadata*>::iterator p_it = playerMetadatas->begin();
	while (p_it != playerMetadatas->end())
	{
		PlayerMetadata* curr_player = p_it->second;
		curr_player->currKillStreak = 0;
		curr_player->currLoseStreak = 0;

		p_it++;
	}

	// per tick values
	leaderBoard->total_shutdowns = 0;
	leaderBoard->deaths_this_tick = 0;
	leaderBoard->total_killstreaks = 0;

	// reset KOTH 
	std::fill(kingsOfTheHill.begin(), kingsOfTheHill.end(), 0);

	// reset scene data
	scene->resetScene();
}


// update skill_map with all archtype meta_data
void ServerGame::readMetaDataForSkills() {
	Skill::load_archtype_data(skill_map, archetype_skillset);
}


ServerInputPacket ServerGame::createInitScenePacket(unsigned int playerId, unsigned int playerRootId) {
	// init scene packet will have the first scenegraph
	unsigned int sgSize;
	char buf[SERVER_TICK_PACKET_SIZE] = {};
	char * bufPtr = buf;

	// serialize client id
	memcpy(bufPtr, &playerId, sizeof(unsigned int));
	bufPtr += sizeof(unsigned int);

	// serialize all usernames; PlayerMeta.username
	for (int client_id = 0; client_id < usernames.size(); client_id++)
	{
		const auto& name = usernames[client_id];
		memcpy(bufPtr, name.data(), name.size());
		bufPtr += USERNAME_BYTES;
	}

	// serialize all archetypes
	for (int client_id = 0; client_id < archetypes.size(); client_id++)
	{
		memcpy(bufPtr, &archetypes[client_id], sizeof(int));
		bufPtr += sizeof(int);
	}

	memcpy(bufPtr, &playerId, sizeof(unsigned int));
	bufPtr += sizeof(unsigned int);
	memcpy(bufPtr, &playerRootId, sizeof(unsigned int));
	bufPtr += sizeof(unsigned int);
	Transform * root = scene->getRoot();
	sgSize = Serialization::serializeSceneGraph(root, bufPtr, scene->serverSceneGraphMap);
	return createServerPacket(INIT_SCENE, static_cast<int>(bufPtr - buf + sgSize), buf);
}


/*
	Creates start kill phase packet by serializing corresponding data.
*/
ServerInputPacket ServerGame::createStartKillPhasePacket()
{

	ServerInputPacket packet{};
	packet.packetType = START_KILL_PHASE;
	packet.size = Serialization::serializeLeaderBoard(packet.data, leaderBoard, playerMetadatas);
	return packet;
}


/*
	Create end game packet with serialized leaderboard.
*/
ServerInputPacket ServerGame::createStartEndPhasePacket()
{
	ServerInputPacket packet{};
	packet.packetType = START_END_GAME_PHASE;
	packet.size = Serialization::serializeLeaderBoard(packet.data, leaderBoard, playerMetadatas);
	return packet;
}


/*
	Create start prep phase packet with serialized leaderboard and gold of all players.
*/
ServerInputPacket ServerGame::createStartPrepPhasePacket()
{
	// (leaderboard, gold, points)
	ServerInputPacket packet{};
	unsigned int sgSize = 0;
	char buf[SERVER_TICK_PACKET_SIZE] = { 0 };
	char* headPtr = buf;
	char* bufPtr = buf;

	// serialize round number
	memcpy(bufPtr, &round_number, sizeof(int));
	bufPtr += sizeof(int);
	sgSize += sizeof(int);

	// serealize leaderboard
	unsigned int leaderBoard_size = 0;
	leaderBoard_size = Serialization::serializeLeaderBoard(bufPtr, leaderBoard, playerMetadatas);
	bufPtr += leaderBoard_size;
	sgSize += leaderBoard_size;

	// serialize gold
	for (int client_id = 0; client_id < GAME_SIZE; client_id++)
	{
		// get clients gold 
		unordered_map<unsigned int, PlayerMetadata*>::iterator p_it = playerMetadatas->find(client_id);
		PlayerMetadata* player_meta = p_it->second;
		player_meta->gold += isPractice() ? 10 : BASE_GOLD;
		if (scene->isBot(client_id)) {
			auto& skills = scene->scenePlayers.at(client_id).availableSkills;
			// Slots: evade, projectile, W, Q. Prioritize each class's main tactic.
			static const int priorities[][4] = {
				{3, 2, 0, 1}, {1, 2, 3, 0}, {3, 2, 0, 1}, {2, 3, 1, 0}
			};
			for (int index : priorities[player_meta->type - MAGE]) {
				auto& skill = skills[index];
				const auto cost = skill.level == 1 ? 10 : 15;
				if (skill.level >= 3 || player_meta->gold < cost) continue;
				player_meta->gold -= cost;
				player_meta->skillLevels.at(skill.skill_id) = ++skill.level;
			}
		}
		int curr_gold = player_meta->gold;
		auto& order = shop[client_id];
		order = ShopState{};
		order.round = round_number;
		order.gold = curr_gold;
		const auto& skills = scene->scenePlayers.at(client_id).availableSkills;
		for (size_t i = 0; i < skills.size(); ++i) order.levels[i] = skills[i].level;
		memcpy(bufPtr, &curr_gold, sizeof(int));
		sgSize += sizeof(int);
		bufPtr += sizeof(int);
	}

	packet.packetType = START_PREP_PHASE;
	packet.size = sgSize;
	memcpy(packet.data, headPtr, sgSize); 

	return packet;

}


//static int packetCounter = 0;

/*
	Create packet with serialized scene graph and leaderboard.
*/
ServerInputPacket ServerGame::createServerTickPacket() {
	ServerInputPacket packet{};
	unsigned int sgSize = 0;
	char buf[SERVER_TICK_PACKET_SIZE] = { 0 };

	char* headPtr = buf; // point to start of buffer
	char* bufPtr = buf;	

	// serialize if user died; default init the first byte (died_this_tick)
	bool died_this_tick = false;
	memcpy(bufPtr, &died_this_tick, sizeof(died_this_tick));
	sgSize += sizeof(died_this_tick);
	bufPtr += sizeof(died_this_tick);

	// serialize client gold
	// NOTE: THIS MUST BE SECOND BYTE 
	int client_gold = 0;
	memcpy(bufPtr, &client_gold, sizeof(int));
	bufPtr += sizeof(int);
	sgSize += sizeof(int);

	// serialize if user silenced; default init the first byte (silenced)
	// NOTE: THIS MUST BE THE THIRD BYTE
	bool silenced = false;
	memcpy(bufPtr, &silenced, sizeof(silenced));
	sgSize += sizeof(silenced);
	bufPtr += sizeof(silenced);
	if (isPractice()) {
		memcpy(bufPtr, &scene->practiceShot, sizeof(PracticeShot));
		sgSize += sizeof(PracticeShot);
		bufPtr += sizeof(PracticeShot);
	}
	if (isArena()) {
		for (unsigned id = 0; id < ARENA_SIZE; ++id) {
			const auto tell = scene->attackTell(id);
			memcpy(bufPtr, &tell, sizeof(tell));
			bufPtr += sizeof(tell);
			sgSize += sizeof(tell);
		}
	}

	// serialize variable number of global sounds to play
	int numSounds = (scene->soundsToPlay).size();
	memcpy(bufPtr, &numSounds, sizeof(int));
	bufPtr += sizeof(int);
	sgSize += sizeof(int);

	// serialize sound
	for (auto& sound : scene->soundsToPlay) {
		memcpy(bufPtr, &sound, sizeof(int));
		bufPtr += sizeof(int);
		sgSize += sizeof(int);
	}

	memcpy(bufPtr, &(scene->warriorIsCharging), sizeof(bool));
	bufPtr += sizeof(bool);
	sgSize += sizeof(bool);
	//scene->warriorIsCharging = false;

	unsigned int animation_size = 0;
	animation_size = Serialization::serializeAnimationMode(scene->scenePlayers, bufPtr); // TODO: double check that this function is correctly returning size
	bufPtr += animation_size;
	sgSize += animation_size;

	// serealize leaderboard
	unsigned int leaderBoard_size = 0;
	leaderBoard_size = Serialization::serializeLeaderBoard(bufPtr, leaderBoard, playerMetadatas);
	bufPtr += leaderBoard_size;
	sgSize += leaderBoard_size;

	unsigned int sceneGraph_size = 0;
	sceneGraph_size += Serialization::serializeSceneGraph(scene->getRoot(), bufPtr, scene->serverSceneGraphMap);
	sgSize += sceneGraph_size;

	// Optional tail keeps the existing scene and packet layout intact.
	Point landing;
	if (scene->meteorLanding(landing)) {
		if (sgSize + sizeof(landing) > sizeof(buf)) {
			logger()->error("Server tick has no space for the Meteor indicator");
		} else {
			memcpy(buf + sgSize, &landing, sizeof(landing));
			sgSize += sizeof(landing);
		}
	}

	// copy all serialized data into packet.data 1 byte offset for boolean (died_this_tick)
	packet.packetType = UPDATE_SCENE_GRAPH;
	packet.size = sgSize;
	memcpy(packet.data, headPtr, sgSize); 

	return packet;

}

ServerInputPacket ServerGame::createServerPacket(ServerPacketType type, int size, char* data)
{
	ServerInputPacket packet{};
	packet.packetType = type;
	packet.size = size;
	if (size) memcpy(packet.data, data, size);
	return packet;
}

void ServerGame::handleClientInputPacket(const ClientInputPacket& packet, int client_id) {
	switch (packet.inputType) {
	case MOVEMENT:
		scene->handlePlayerMovement(client_id, packet.finalLocation);
		break;
	case STOP_MOVING: {
		auto& actor = scene->scenePlayers.at(client_id);
		if (!actor.warriorIsChargingServer) actor.setDestination(actor.currentPos);
		break;
	}
	case SKILL:
		scene->handlePlayerSkill(client_id, packet.finalLocation, packet.skill_id,
			skill_map, playerMetadatas->at(client_id));
		break;
	case RESPAWN:
		scene->handlePlayerRespawn(client_id);
		break;
	default:
		break;
	}
}