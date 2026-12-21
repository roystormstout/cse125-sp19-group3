#include "ClientGame.h"
#include "ClientNetwork.hpp"
#include "Logger.hpp"
#include "sysexits.h"
#include <chrono>

#include "main.h"
#include "../../rendering/ClientScene.h"
#include "../../rendering/Serialization.h"


GLFWwindow * window = 0;


/*
	Constructor: parse config and initialize all data.
*/
ClientGame::ClientGame(string host, string port, int char_select_time) 
{
	this->char_select_time = char_select_time;
	address = host + ":" + port;

	leaderBoard   = new LeaderBoard();
	network		  = new ClientNetwork(host.c_str(), port.c_str());
	killstreak_data = new list<int>();

	round_number  = 1;
}


void error_callback(int error, const char* description)
{
	// Print error
	fputs(description, stderr);
}


void setup_callbacks(ClientStatus status)
{
	// Set the error callback
	glfwSetErrorCallback(error_callback);
	// Set the key callback
	if (status == KILL) {
		glfwSetCharCallback(window, NULL);
		glfwSetKeyCallback(window, Window_static::key_callback);
	}
	else if (status == LOBBY){
		glfwSetCharCallback(window, Window_static::text_callback);
		glfwSetKeyCallback(window, Window_static::key_callback);
	}
	else {
		glfwSetCharCallback(window, NULL);
		glfwSetKeyCallback(window, Window_static::key_callback);
	}
	// Set the mouse callback
	glfwSetMouseButtonCallback(window, Window_static::mouse_button_callback);
	// Set the scroll callback
	//glfwSetScrollCallback(window, Window_static::scroll_callback);
	// Set the window resize callback
	glfwSetFramebufferSizeCallback(window, Window_static::resize_callback);
}


void setup_glew()
{
	// Initialize GLEW. Not needed on OSX systems.
#ifndef __APPLE__
	GLenum err = glewInit();
	if (GLEW_OK != err || !GLEW_VERSION_3_3)
	{
		if (err != GLEW_OK) fprintf(stderr, "GLEW: %s\n", glewGetErrorString(err));
		fprintf(stderr, "Killstreak requires OpenGL 3.3 or newer.\n");
		glfwTerminate();
		exit(EXIT_FAILURE);
	}
	fprintf(stdout, "Current GLEW version: %s\n", glewGetString(GLEW_VERSION));
#endif
}


void setup_opengl_settings()
{
#ifndef __APPLE__
	// Setup GLEW. Don't do this on OSX systems.
	setup_glew();
#endif
	// Enable depth buffering
	glEnable(GL_DEPTH_TEST);
	// Related to shaders and z value comparisons for the depth buffer
	glDepthFunc(GL_LEQUAL);
	// Set polygon drawing mode to fill front and back of each polygon
	// You can also use the paramter of GL_LINE instead of GL_FILL to see wireframes
	glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
	// Disable backface culling to render both sides of polygons
	glDisable(GL_CULL_FACE);
	// Set clear color
	glClearColor(0.80f, 0.84f, 0.81f, 1.0f);
}


void print_versions()
{
	// Get info of GPU and supported OpenGL version
	printf("Renderer: %s\n", glGetString(GL_RENDERER));
	printf("OpenGL version supported %s\n", glGetString(GL_VERSION));

	//If the shading language symbol is defined
#ifdef GL_SHADING_LANGUAGE_VERSION
	std::printf("Supported GLSL version is %s.\n", (char *)glGetString(GL_SHADING_LANGUAGE_VERSION));
#endif
}


/*
	Launch new thread to keep an open recv() connection with the server. 
*/
void ClientGame::listenToServer(void* arg)
{
	auto& game = *static_cast<ClientGame*>(arg);
	while (auto packet = game.network->receivePacket()) {
		{
			lock_guard<mutex> lock(game.queueLock);
			game.serverPackets.push(std::move(packet));
		}
	}
	{
		lock_guard<mutex> lock(game.queueLock);
		game.disconnected = true;
	}
}

void ClientGame::connectionLost()
{
	logger()->error("Lost connection to {}", address);
	currPhase = LOST;
	setup_callbacks(currPhase);
}


/*
	Send initial request to server asking to join game. Will hang until request accepted 
	by server and initial data is sent back to client.
	Once client gets pre-game metadata they will remain in the lobby until game start.

	-- Return 1 on success, 0 on failure
*/
int ClientGame::join_game()
{
	auto log = logger();


	log->info("Sending initialization packet...");

	// send initial request to server (ask to join game, start my thread on the server!)
	ClientInputPacket init_packet = createInitPacket();
	int iResult = network->sendToServer(init_packet);

	if (iResult != sizeof(ClientInputPacket))
	{
		log->error("Failure sending packet, only sent {} of {} bytes", iResult, sizeof(ClientInputPacket));
		fprintf(stderr, "Could not contact the lobby at %s.\n", address.c_str());
		return 0;
	}


	// block until receive servers welcome package (telling us we're accepted and in lobby)
	const DWORD timeout = 10000;
	setsockopt(network->ConnectSocket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
	auto packet = network->receivePacket();
	const DWORD infinite = 0;
	setsockopt(network->ConnectSocket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&infinite), sizeof(infinite));
	if (!packet)									// error 
	{
		log->error("Error receiving servers initialization packet");
		fprintf(stderr, "No lobby response from %s. Check the address and game version.\n", address.c_str());
		return 0;
	}

	if (packet->packetType == ROOM_FULL) {
		fprintf(stderr, "Lobby full or match already started. Join the next match.\n");
		return 0;
	}
	if (packet->packetType != WELCOME || packet->size != sizeof(client_id)) {
		fprintf(stderr, "Incompatible lobby. Use the same game build as the host.\n");
		return 0;
	}
	memcpy(&client_id, packet->data, sizeof(client_id));
	if (client_id < 0 || client_id >= GAME_SIZE) {
		log->error("Invalid lobby slot");
		return 0;
	}
	if (_beginthread(listenToServer, 0, this) == static_cast<uintptr_t>(-1)) {
		log->error("Could not start the server listener");
		return 0;
	}
	return 1;
}


/*
	Switch from kill phase to prepare phase...
*/
void ClientGame::endKillPhase()
{
	logger()->debug("Sending kill phase over request to server!");

	// send empty packet to server telling them clients kill phase is over (time up)
	ClientInputPacket endKillPacket = createEndKillPhasePacket();
	int iResult = network->sendToServer(endKillPacket);
	if (iResult != sizeof(endKillPacket))
	{
		connectionLost();
		return;
	}
	
	Window_static::playTimeup();
	currPhase = ROUND_WAIT;
}

void ClientGame::finishRound(ServerInputPacket& packet) {
	const bool finished = packet.packetType == START_END_GAME_PHASE;
	const int completedRound = round_number;
	char* data = packet.data;
	if (!finished) {
		memcpy(&round_number, data, sizeof(round_number));
		data += sizeof(round_number);
		Window_static::setRoundNumber(round_number);
	}
	data += Serialization::deserializeLeaderBoard(data, leaderBoard, killstreak_data);
	if (isPractice()) {
		practiceHits[completedRound - 1] = leaderBoard->currentKills[client_id];
		practiceDeaths[completedRound - 1] = leaderBoard->currentDeaths[client_id];
	}
	if (finished) {
		if (isPractice()) {
			currPhase = SUMMARY;
			Window_static::playVictory();
		} else {
			prepareTimer = chrono::seconds(ENDGAME_TIME);
			currPhase = FINAL;
		}
		return;
	}
	for (int id = 0; id < GAME_SIZE; ++id) {
		memcpy(&leaderBoard->currGold[id], data, sizeof(int));
		data += sizeof(int);
	}
	Window_static::updatePlayerGold(leaderBoard->currGold[client_id]);
	Window_static::playPreparePhaseBGM();
	prepareTimer = chrono::seconds(PREPHASE_TIME);
	currPhase = PREPARE;
}


/*
	Switch from prep phase to kill phase...
*/
void ClientGame::endPrepPhase()
{

	logger()->debug("Sending prep phase over request to server!");

	ClientInputPacket endPrepPacket{};
	unsigned int sgSize = 0;
	char buf[END_PHASE_PACKET_SIZE] = { 0 };

	char* headPtr = buf; // point to start of buffer
	char* bufPtr = buf;	 // follow next open space of buffer 

	// serialize clients gold (from scenePlayer)
	int curr_gold = Window_static::getPlayerGold();
	memcpy(bufPtr, &curr_gold, sizeof(int));
	bufPtr += sizeof(int);
	sgSize += sizeof(int);

	// get skills for player 
	vector<Skill> curr_skills = Window_static::getPlayerSkills();

	// serialize number of skills
	int skill_sz = curr_skills.size();
	memcpy(bufPtr, &skill_sz, sizeof(int));
	bufPtr += sizeof(int);
	sgSize += sizeof(int);

	// serialize all skill levels 
	for (int i = 0; i < skill_sz; i++)
	{
		unsigned int cur_level = curr_skills[i].level;
		memcpy(bufPtr, &cur_level, sizeof(unsigned int));
		bufPtr += sizeof(unsigned int);
		sgSize += sizeof(int);
	}

	// serialize investment
	vector<int> investment = Window_static::getInvestmentInfo();
	previousStake = investment[0];
	previousPick = static_cast<ArcheType>(investment[1]);

	// serialize amount invested
	memcpy(bufPtr, &investment[0], sizeof(int));
	bufPtr += sizeof(int);
	sgSize += sizeof(int);

	// serialize player bet on
	memcpy(bufPtr, &investment[1], sizeof(ArcheType));
	bufPtr += sizeof(ArcheType);
	sgSize += sizeof(ArcheType);
	Window_static::clearInvestmentInfo();

	// serialize cheating
	memcpy(bufPtr, &cheatingPoints, sizeof(unsigned int));
	bufPtr += sizeof(unsigned int);
	sgSize += sizeof(int);
	cheatingPoints = 0;

	// create packet; copy all serialized data into packet.data & send to server
	endPrepPacket.inputType = END_PREP_PHASE;
	endPrepPacket.size = sgSize;
	endPrepPacket.skill_id = 0;
	endPrepPacket.finalLocation = NULL_POINT;
	memcpy(endPrepPacket.data, headPtr, sgSize); 

	int iResult = network->sendToServer(endPrepPacket);
	if (iResult != sizeof(endPrepPacket))
	{
		connectionLost();
		return;
	}
	currPhase = SHOP_WAIT;
}

void ClientGame::beginRound(ServerInputPacket& packet) {
	Serialization::deserializeLeaderBoard(packet.data, leaderBoard, killstreak_data);

	// reset scene 
	Window_static::scene->resetPreKillPhase();

	// server starting kill phase!
	if (round_number == TOTAL_ROUNDS) {
		Window_static::playFinalRoundBGM();
	}
	else {
		Window_static::playKillPhaseBGM();
	}
	currPhase = KILL;
	prepareTimer = chrono::seconds(KILLPHASE_TIME + (round_number == TOTAL_ROUNDS ? 30 : 0));
}


void ClientGame::stepClass(int direction) {
	for (int i = 0; i < ARENA_SIZE; ++i) {
		lobbyClass = static_cast<ArcheType>(MAGE + (lobbyClass - MAGE + direction + ARENA_SIZE) % ARENA_SIZE);
		if (!taken(lobbyClass)) break;
	}
}

void ClientGame::lobbyAction(InputType type) {
	if (pending || currPhase != LOBBY) return;
	if (type == START_GAME_INFO && !canStart()) return;
	pending = true;
	if (network->sendToServer(createClientInputPacket(type, NULL_POINT, -1)) != sizeof(ClientInputPacket))
		connectionLost();
}


/*
	Called to switch from Lobby -> kill -> prep -> etc..
*/
int ClientGame::switchPhase() {
	auto log = logger();
	switch (currPhase)
	{
		// kill phase over --> request to start prep phase
		case KILL: endKillPhase(); break;

		// prepare phase over --> request to start kill phase
		case PREPARE: endPrepPhase(); break;

		// TODO: End game scene
		case FINAL: 
			logger()->debug("GAME OVER!!!!");
			Window_static::playVictory();
			currPhase = SUMMARY;
			break;

		// should never occur
		default: logger()->error("INVALID PHASE!"); break;
	}

	setup_callbacks(currPhase);
	Window_static::resetGUIStatus();
	return 1;
}


void ClientGame::run() {
	auto log = logger();
	log->info("Client running...");

	// attempt to join game
	int iResult = join_game();
	if (!iResult)
	{
		log->error("Closing connection");
		network->closeSocket();
		exit(EXIT_FAILURE);
	}

	// Create the GLFW window
	window = Window_static::create_window();
	if (!window) exit(EXIT_FAILURE);
	// Setup OpenGL settings, including lighting, materials, etc.
	setup_opengl_settings();
	// Print OpenGL and GLSL versions
	print_versions();
	fflush(stdout);
	// Setup callbacks
	setup_callbacks(currPhase);

	// Initialize objects/pointers for rendering
	Window_static::initialize_objects(this, network, leaderBoard, killstreak_data);
	Window_static::initialize_UI(window);
	log->info("Lobby ready");
	if (spectating() || replayClass != NONE) {
		lobbyClass = spectating() ? MAGE : replayClass;
		sendCharacterSelection(spectating() ? "Ember" : "Player", lobbyClass);
	}

	// Loop while GLFW window should stay open
	while (!glfwWindowShouldClose(window))
	{
		const auto start = Clock::now();
		ServerInputQueue inputPackets;
		bool closed;
		{
			lock_guard<mutex> lock(queueLock);
			closed = disconnected;
			inputPackets.swap(serverPackets);
		}
		while (!inputPackets.empty()) {
			handleServerInputPacket(*inputPackets.front());
			inputPackets.pop();
		}
		if (closed && currPhase != FINAL && currPhase != SUMMARY && currPhase != LOST)
			connectionLost();
		// Lobby Phase
		if (currPhase == LOBBY || currPhase == ROUND_WAIT || currPhase == SHOP_WAIT || currPhase == LOST) {
			Window_static::display_callback(window);
		}
		else if (currPhase == ClientStatus::KILL) {

			// Main render display callback. Rendering of objects is done here.
			Window_static::display_callback(window);
			// Idle callback. Updating objects, etc. can be done here.
			Window_static::idle_callback();


			// TODO: REMOVE ******

			// any killstreaks?
			if (!leaderBoard->curr_killstreaks.empty()) {
				Window_static::playKillStreak();
			}

			while (!leaderBoard->curr_killstreaks.empty())
			{
				int curr_id = leaderBoard->curr_killstreaks.front();
				leaderBoard->curr_killstreaks.pop_front();
				int curr_kills = leaderBoard->curr_killstreaks.front();
				leaderBoard->curr_killstreaks.pop_front();

				string curr_name = Window_static::getUsernames()[curr_id];
				logger()->debug("{} has a KILLSTREAK of {}!", curr_name, curr_kills);
			}

			if (!leaderBoard->curr_shutdowns.empty()) {
				Window_static::playShutdown();
			}
			// any shutdowns?
			while (!leaderBoard->curr_shutdowns.empty())
			{
				int killer_id = leaderBoard->curr_shutdowns.front();
				leaderBoard->curr_shutdowns.pop_front();
				int dead_id = leaderBoard->curr_shutdowns.front();
				leaderBoard->curr_shutdowns.pop_front();

				string killer_name = Window_static::getUsernames()[killer_id];
				string dead_name = Window_static::getUsernames()[dead_id];
				logger()->debug("{} SHUTDOWN {}!", killer_name, dead_name);
			}



			// TODO: REMOVE ******

			// update all timers based on time elapsed
			auto end = Clock::now();
			nanoseconds elapsed = chrono::duration_cast<nanoseconds>(end - start);
			Window_static::updateTimers(elapsed);
			auto previousTime = prepareTimer;
			prepareTimer -= elapsed;
			auto timetoPlayCountdown = nanoseconds(std::chrono::seconds((int)TIMER_COUNTDOWN));
			if (previousTime > timetoPlayCountdown && prepareTimer <= timetoPlayCountdown) {
				Window_static::playCountdown();
			}
		}
		else {
			// Prepare Phase
			Window_static::display_callback(window);
			auto end = Clock::now();
			nanoseconds elapsed = chrono::duration_cast<nanoseconds>(end - start);
			auto previousTime = prepareTimer;
			prepareTimer -= elapsed;
			auto timeToPlayCountdown = nanoseconds(std::chrono::seconds((int)TIMER_COUNTDOWN));
			if (previousTime > timeToPlayCountdown && prepareTimer <= timeToPlayCountdown) {
				Window_static::playCountdown();
			}
			
		}

	}

	Window_static::clean_up();
	// Destroy the window
	glfwDestroyWindow(window);
	// Terminate GLFW
	glfwTerminate();

	exit(exitCode);
	
}

void ClientGame::sendCharacterSelection(const string& username, ArcheType character) {
	if (pending || currPhase != LOBBY || username.empty() || username.size() >= USERNAME_BYTES) return;
	auto packet = createClientInputPacket(CHAR_SELECT, NULL_POINT, character);
	packet.size = int(username.size());
	memcpy(packet.data, username.data(), packet.size);
	pending = true;
	if (network->sendToServer(packet) != sizeof(packet)) connectionLost();
}

ClientInputPacket ClientGame::createClientInputPacket(InputType type, Point finalLocation, int skill_id)
{
	return {type, finalLocation, skill_id, 0, {}};
}

ClientInputPacket ClientGame::createMovementPacket(Point newLocation) {
	return createClientInputPacket(MOVEMENT, newLocation, -1);
}

ClientInputPacket ClientGame::createSkillPacket(Point destLocation, int skill_id) {
	return createClientInputPacket(SKILL, destLocation, skill_id);
}

ClientInputPacket ClientGame::createRespawnPacket()
{
	return createClientInputPacket(RESPAWN, NULL_POINT, -1);
}

ClientInputPacket ClientGame::createEndKillPhasePacket()
{
	return createClientInputPacket(END_KILL_PHASE, NULL_POINT, -1);
}

ClientInputPacket ClientGame::createInitPacket() {
	return createClientInputPacket(INIT_CONN, NULL_POINT, PROTOCOL_VERSION);
}

/*
	Delegates to function corresponding to packet-type. Handles each specific 
	packet accordingly.
*/
void ClientGame::handleServerInputPacket(ServerInputPacket& packet) {
	const auto previous = currPhase;
	switch (packet.packetType) {
	case ROOM_STATE:
		if (packet.size != sizeof(lobby)) {
			connectionLost();
			return;
		}
		{
			const int previousHost = lobby.host;
			memcpy(&lobby, packet.data, sizeof(lobby));
			if (previousHost >= 0 && previousHost != client_id && lobby.host == client_id)
				promoted = true;
			if (!inRoom() && !previewing && taken(lobbyClass)) stepClass(1);
		}
		pending = false;
		break;
	case CLASS_TAKEN:
		pending = false;
		previewing = false;
		break;
	case INIT_SCENE:
		if (!inRoom()) {
			connectionLost();
			return;
		}
		lobbyClass = lobby.slots[client_id].type;
		Window_static::initialize_skills(lobbyClass);
		client_id = Window_static::scene->handleInitScenePacket(packet.data);
		currPhase = KILL;
		prepareTimer = chrono::seconds(KILLPHASE_TIME);
		break;
	case BOT_TAKEOVER: {
		unsigned id;
		if (packet.size != sizeof(id)) break;
		memcpy(&id, packet.data, sizeof(id));
		if (id < Window_static::scene->usernames.size()) {
			lobby.slots[id].connected = false;
			Window_static::scene->usernames[id] = string("AI ") + lobby.slots[id].name;
		}
		break;
	}
	case START_PREP_PHASE:
	case START_END_GAME_PHASE:
		finishRound(packet);
		break;
	case START_KILL_PHASE:
		beginRound(packet);
		break;
	case UPDATE_SCENE_GRAPH:
		if (currPhase == KILL) Window_static::scene->handleServerTickPacket(packet);
		break;
	default:
		break;
	}
	if (previous != currPhase) {
		setup_callbacks(currPhase);
		Window_static::resetGUIStatus();
	}
}
