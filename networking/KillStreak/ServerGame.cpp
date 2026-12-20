#include "sysexits.h"
#include "logger.hpp"
#include "ServerGame.hpp"
#include "ServerNetwork.hpp"
#include "PlayerData.hpp"
#include "CoreTypes.hpp"
#include "nlohmann\json.hpp"
#include <fstream>
#include <atomic>

#include <string>
#include <process.h>					// threads
#include <windows.h>					// sleep

#define LOBBY_START_TIME	 500		// wait this long (ms) after all players connect

#define KILL_PHASE			 0 
#define PREP_PHASE			 1
#define END_GAME_PHASE		 2

static std::atomic<bool> game_start{false};
static std::atomic<bool> character_select_start{false};
static std::atomic<int> characters_selected{0};

using json = nlohmann::json;
using namespace std;


/*
	Parse data from config file for server. Then initialize 
	server network (create socket) and initialize data.
*/
ServerGame::ServerGame(string host, string port, double tick_rate) 
{
	auto log = logger();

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

	char_select_lock = new mutex();
	kingsOfTheHill = vector<int>(GAME_SIZE, 0);

}


/*
	Receives clients packet to request a character and username. Checks if character 
	has already been selected, if so sends packet to user informing them of unavailable 
	characters. Will continue waiting for client input until the client selects a valid character.
*/
void character_selection_phase(client_data* client_arg)
{

	logger()->info("CT <{}>: Waiting for clients character selection", client_arg->id);

	int selected = 0;
	int client_id = client_arg->id;
	ServerNetwork * network = client_arg->network;

	do
	{

		// block on recv() until get clients character selection
		ClientSelectionPacket selection{};
		if (!network->receiveSelectionPacket(client_id, selection) ||
			selection.inputType != CHAR_SELECT || selection.type < MAGE || selection.type > KING ||
			selection.username[USERNAME_BYTES - 1] != '\0') {
			logger()->error("Missing or invalid character selection from client {}", client_id);
			exit(EXIT_FAILURE);
		}
		ArcheType character_type = selection.type;

		// grab character select lock & check if character available
		client_arg->char_lock->lock();
		unordered_map<ArcheType, int>::iterator c_it = client_arg->selected_chars_map_ptr->find(character_type);

		// unavailable.. tell client what characters have been selected; loop again;
		if (c_it != client_arg->selected_chars_map_ptr->end())	
		{
			logger()->info("Client <{}>: Requested character unavailable", client_id);
			
			string data_str = "0";				// first byte 0 means failure

			// find all unavailable characters & add to enum index to data
			c_it = client_arg->selected_chars_map_ptr->begin();
			while ( c_it != client_arg->selected_chars_map_ptr->end())
			{
				data_str += to_string(c_it->first);
				c_it++;
			}

			client_arg->char_lock->unlock();	// release lock

			// convert to char* 
			int sz = data_str.length();
			char data[1024];
			strcpy(data, data_str.c_str());
			logger()->info("Client <{}>: Sending request to pick again!", client_id);

			// send packet
			ServerInputPacket char_response_packet = network->createCharSelectPacket(data, sz);
			network->sendToClient(client_id, char_response_packet);

		}
		else	// character available
		{

			// make character unavailable
			client_arg->selected_chars_map_ptr->insert({ character_type, client_id });

			// allocate meta data 
			std::string username = selection.username;
			PlayerMetadata* player = new PlayerMetadata(client_id, username, character_type, 
				client_arg->skill_map_ptr, client_arg->archetype_skillset_ptr);

			// add to map & release lock
			client_arg->playerMetadatas_ptr->insert({ client_id, player });
			client_arg->char_lock->unlock();		 

			// send packet telling client of successful selection (1 as first byte of data)
			char data[] = "1";		
			ServerInputPacket char_response_packet = network->createCharSelectPacket(data,1);
			network->sendToClient(client_id, char_response_packet);

			logger()->info("Client <{}>: Selected Username {} and ArcheType: {}", client_id, username, character_type);
			selected = 1;		// end loop
		}

	} while (!selected);		// until unique character selected

}


/*
	Launch thread for new client. Waits until all players connected and 
	game starts. Will then consistently recv() data from client one packet size 
	at a time into a buffer. Once full packet is read, its deserialzied into a 
	ClientInputPacket struct and added to the client threads queue. Packets sent
	to the client threads queue are ready to be processed by the server.

	client_data passed to thread (arg), contains client ID & pointer to client
	thread queue & server network.

	Note: log->info( ... ) 'CT {}:' stands for 'Client Thread <ID>:' 
*/
void client_session(void *arg)
{
	auto log = logger();

	// get client data
	client_data *client_arg = (client_data*) arg;
	int client_id = client_arg->id;
	ServerNetwork * network = client_arg->network;

	log->info("CT <{}>: Launching new client thread", client_id);

	// block until character selection phase
	while (!character_select_start) Sleep(1);

	// handle clients character selection
	character_selection_phase(client_arg);

	// end character selection phase if all characters selected
	++characters_selected;

	if (!game_start) log->info("CT <{}>: Waiting for game to start", client_arg->id);
	while (!game_start) Sleep(1);


	// GAME STARTING ****************************************************
	// receive from client until end of game sending deserialized packets to queue

	log->info("CT <{}>: Game started -> Receiving from client!", client_arg->id);

	ClientInputPacket packet;
	while (network->receivePacket(client_id, packet)) {
		lock_guard<mutex> lock(client_arg->queueLock);
		client_arg->packets.push(packet);
	}
}


/*
	Accept incoming connections for human players. Launch a new thread
	for each accepted client. Each thread will recv() indefinently add 
	packets to the main queue.
*/
void ServerGame::launch_client_threads()
{
	auto log = logger();

	unsigned int client_id = 0;		
	while (client_id < clientCount())
	{

		log->info("MT: Waiting for {} player(s)...", clientCount() - client_id);

		// accpet inc. connection (blocking)
		bool ret_accept = network->acceptNewClient(client_id);		
		if (!ret_accept) continue; // failed to make conn?

		// The deque keeps session addresses stable when another player joins.
		client_data_list.emplace_back();
		auto& client = client_data_list.back();
		client.id = client_id - 1;
		client.network = network;
		client.skill_map_ptr = skill_map;
		client.playerMetadatas_ptr = playerMetadatas;
		client.archetype_skillset_ptr = archetype_skillset;
		client.selected_chars_map_ptr = selected_characters;
		client.char_lock = char_select_lock;
		if (!network->sendToClient(client.id, createWelcomePacket()) ||
			_beginthread(client_session, 0, &client) == static_cast<uintptr_t>(-1)) {
			log->error("Could not start client session {}", client.id);
			network->closeClientSocket(client.id);
			exit(EXIT_FAILURE);
		}

	}

}


/*
	Handles the game lobby. Accepts incoming connections from clients until 
	enough players are found for one full game. Will wait LOBBY_START_TIME (ms)
	after all players connected to begin match by setting 'game_start' to 1.
*/
void ServerGame::game_match()
{
	auto log = logger();

	// accept incoming connections & launch new thread for each client
	launch_client_threads();

	// all clients connected, wait LOBBY_START_TIME (ms) before starting character selection
	log->info("MT: Character selection starting in {} seconds...", LOBBY_START_TIME/1000);
	Sleep(LOBBY_START_TIME);					

	// broadcast character selection packet to all clients (tell them to select username/character)
	log->info("MT: Broadcasting character selection packet to all clients!");
	char buf[1024] = { 0 };
	ServerInputPacket char_select_packet = createCharSelectPacket(buf,0);
	network->broadcastSend(char_select_packet);

	// start character selection & wait for it to complete (handled by client threads)
	character_select_start = true;
	logger()->info("MT: Waiting for character selection phase to end");
	while (characters_selected < clientCount()) Sleep(1);

	// received all character selections... tell clients to display game info UI
	log->info("All client character selections received, display game info scene...");
	ServerInputPacket game_info_packet = createServerPacket(GAME_INFO_PHASE, 0, buf);
	network->broadcastSend(game_info_packet);

	// wait until all clients send end game info packet; drop all other packets
	int curr_client = 0;
	while(curr_client < clientCount())
	{
		ClientInputPacket packet;
		if (!network->receivePacket(curr_client, packet)) {
			log->error("Client {} disconnected during game setup", curr_client);
			exit(EXIT_FAILURE);
		}
		if (packet.inputType == START_GAME_INFO) curr_client++;
	}

	log->info("All clients ended game info phase... initializing game...");
	if (isPractice()) {
		// Animation state is keyed by class, so the target needs its own model.
		const auto type = playerMetadatas->at(0)->type == WARRIOR ? MAGE : WARRIOR;
		(*playerMetadatas)[PRACTICE_TARGET] = new PlayerMetadata(
			PRACTICE_TARGET, "Target", type, skill_map, archetype_skillset);
		(*selected_characters)[type] = PRACTICE_TARGET;
	}
	if (isArena()) {
		const char* names[] = {"Ember", "Shade", "Flint", "Crown"};
		int id = 1;
		for (auto type : {MAGE, ASSASSIN, WARRIOR, KING}) {
			if (selected_characters->count(type)) continue;
			(*playerMetadatas)[id] = new PlayerMetadata(id, names[type-MAGE], type, skill_map, archetype_skillset);
			(*selected_characters)[type] = id++;
		}
	}
	for (int id = 0; id < GAME_SIZE; ++id) {
		const auto player = playerMetadatas->at(id);
		usernames[id] = player->username;
		archetypes[id] = player->type;
		scene->addPlayer(id, player->type);
	}

	// Init players in the scene; send initScene packet to all clients (tells players game is initializing)
	for (const auto& client : client_data_list) {
		unsigned int client_id = client.id;
		ServerInputPacket initScene_packet = createInitScenePacket(client_id, scene->scenePlayers[client_id].root_id);
		int bytes_sent = network->sendToClient(client_id, initScene_packet);
	}

	scene->initEnv();

	// Tell all client threads to begin the game!
	game_start = true;
}


/* 
	Main server loop that runs after the network is setup. 
	Server will block on game_match until enough players have joined,
	then it'll begin the main game loop. 
	A new thread is created for each incoming client.

	Note: log->info( ... ) 'MT' stands for 'Main Thread'
*/
void ServerGame::launch() {
	auto log = logger();

	// launch lobby; accept players until game full
	log->info("MT: Game server live - Launching lobby!");
	game_match();	

	// GAME START *************************************************

	double ns = 1000000000.0 / tick_rate;
	double delta = 0;
	auto lastTime = Clock::now();
	
	int current_phase = KILL_PHASE;

	log->info("Server is about to enter game loop!");
	// GAME LOOP
	while (current_phase != END_GAME_PHASE) {
		auto now = Clock::now();
		dsec ds = now - lastTime;
		nanoseconds duration = chrono::duration_cast<nanoseconds>(ds);
		delta += (duration.count() / ns);
		lastTime = now;

		if (delta < 1) Sleep(1);
		while (delta >= 1 && current_phase != END_GAME_PHASE) {
			delta--;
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


/*
	Runs on every server tick. Empties all client_thread queues, updates the game state, and 
	broadcasts updated state back to all clients.
	-- Return next phase next server tick should be on
*/
int ServerGame::updateKillPhase() {
	auto log = logger();
	// log->info("MT: Game server kill phase update...");

	// clear the sounds vector
	(scene->soundsToPlay).clear();
	scene->feedback = CombatFeedback{};

	// Freeze combat on the first timeout, but count each human client only once.
	for (auto& client : client_data_list) {
		auto packets = client.drain();
		while (!packets.empty()) {
			const auto& packet = packets.front();
			if (packet.inputType == END_KILL_PHASE) readyClients.set(client.id);
			else if (readyClients.none()) handleClientInputPacket(packet, client.id);
			packets.pop();
		}
	}
	if (readyClients.any()) {
		if (readyClients.count() < client_data_list.size()) return KILL_PHASE;
		readyClients.reset();
		if (!isPractice() && round_number > 1)
			calculateRoundInvestment(leaderBoard->getRoundWinner(selected_characters));
		leaderBoard->awardRoundPoints(round_number);
		if (!isLocalMatch()) Sleep(3000);
		if (spectating() || round_number == TOTAL_ROUNDS) {
			network->broadcastSend(createStartEndPhasePacket());
			return END_GAME_PHASE;
		}
		++round_number;
		network->broadcastSend(createStartPrepPhasePacket());
		return PREP_PHASE;
	}

	scene->update(round_number);

	// KOTH rounds 3 & 4
	if (!isPractice() && (round_number == 3 || round_number == 4)) handleKingOfTheHill();

	// Serialize scene graph & leaderboard -> send packet to clients
	ServerInputPacket serverTickPacket = createServerTickPacket();

	// send packet to each client; update packet if they died this tick
	for (const auto& client : client_data_list)
	{
		unsigned int client_id = client.id;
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
	for (auto& client : client_data_list) {
		auto packets = client.drain();
		const auto id = client.id;
		while (!packets.empty() && !readyClients.test(id)) {
			const auto packet = packets.front();
			packets.pop();
			if (packet.inputType != END_PREP_PHASE) continue;
			auto& player = scene->scenePlayers.at(id);
			const auto expectedSize = 3 * sizeof(int) + sizeof(ArcheType) +
				(player.availableSkills.size() + 1) * sizeof(unsigned int);
			int skillCount;
			memcpy(&skillCount, packet.data + sizeof(int), sizeof(skillCount));
			if (packet.size != expectedSize || skillCount != player.availableSkills.size()) {
				log->error("Unexpected shop packet for player {}", id);
				continue;
			}
			auto& metadata = *playerMetadatas->at(id);
			memcpy(&metadata.gold, packet.data, sizeof(int));
			const char* data = packet.data + 2 * sizeof(int);
			for (auto& skill : player.availableSkills) {
				memcpy(&skill.level, data, sizeof(skill.level));
				metadata.skillLevels.at(skill.skill_id) = skill.level;
				data += sizeof(skill.level);
			}
			memcpy(&player.amount_invested, data, sizeof(int));
			data += sizeof(int);
			memcpy(&player.player_invested_in, data, sizeof(ArcheType));
			data += sizeof(ArcheType);
			unsigned int purchasedPoints;
			memcpy(&purchasedPoints, data, sizeof(purchasedPoints));
			leaderBoard->currPoints[id] += purchasedPoints;
			readyClients.set(id);
		}
	}
	if (readyClients.count() < client_data_list.size()) return PREP_PHASE;
	readyClients.reset();
	resetValuesPreKillPhase();
	network->broadcastSend(createStartKillPhasePacket());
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
		if (isArena() && client_id >= firstRival()) {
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
		for (unsigned id = firstRival(); id < ARENA_SIZE; ++id) {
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
	memcpy(packet.data, data, size);
	return packet;
}

ServerInputPacket ServerGame::createWelcomePacket() {
	char buf[1024] = { 0 };
	return createServerPacket(WELCOME, 0, buf);
}

/*
	Create packet telling clients to select their username and character.
	Result of -1 is initial packet with no body, otherwise serialzie data. 
	First integer is result (0 for failure, 1 for success).
	Second integer is the concatenated indices that are unavailable in the 
	character enum types. 
		--> Example: If HUMAN and MAGE are unavailable then 01 will be the value
		--> Can then read one byte at a time
*/
ServerInputPacket ServerGame::createCharSelectPacket(char* data, int size)
{
	return createServerPacket(CHAR_SELECT_PHASE, size, data);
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