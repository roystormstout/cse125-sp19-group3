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
		game.packetReady.notify_one();
	}
	{
		lock_guard<mutex> lock(game.queueLock);
		game.disconnected = true;
	}
	game.packetReady.notify_one();
}

std::unique_ptr<ServerInputPacket> ClientGame::waitForPhase(ServerPacketType expected)
{
	unique_lock<mutex> lock(queueLock);
	for (;;) {
		packetReady.wait(lock, [this] { return disconnected || !serverPackets.empty(); });
		if (serverPackets.empty()) {
			logger()->error("Server disconnected while waiting for a phase change");
			exit(EXIT_FAILURE);
		}
		auto packet = std::move(serverPackets.front());
		serverPackets.pop();
		if (packet->packetType == expected ||
			(expected == START_PREP_PHASE && packet->packetType == START_END_GAME_PHASE))
			return packet;
	}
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

	// error?
	if (iResult != sizeof(ClientInputPacket))
	{
		log->error("Failure sending packet, only sent {} of {} bytes", iResult, sizeof(ClientInputPacket));
		return 0;
	} 
	if (iResult == SOCKET_ERROR)
	{
		log->error("Send failed with error: {}", WSAGetLastError());
		WSACleanup();
		return 0;
	}


	// block until receive servers welcome package (telling us we're accepted and in lobby)
	auto packet = network->receivePacket();
	if (!packet)									// error 
	{
		log->error("Error receiving servers initialization packet");
		return 0;
	}

	// a little bit hardcoded imo but ok
	if (packet->packetType != WELCOME)			// not welcome packet
	{
		log->error("Invalid initialization packet sent from server");
		return 0;
	}


	/* 
	CLIENT JOINED LOBBY ************************************************
		--> Block on recv() until server sends confirmation that all players joined 
			and its starting character selection 
	*/
	log->info("Received servers welcome packet, waiting in lobby for all players to join...");
	
	// block until server sends Character selection packet
	auto char_select_packet = network->receivePacket();
	if (!char_select_packet || char_select_packet->packetType != CHAR_SELECT_PHASE) {
		log->error("Expected character selection after joining the lobby");
		return 0;
	}
	log->info("received character selection packet from server");

	return 1;
}

int ClientGame::waitingInitScene() {
	auto log = logger();

	auto initScenePacket = network->receivePacket();
	if (!initScenePacket || initScenePacket->packetType != INIT_SCENE) {
		log->error("Expected the initial scene from the server");
		return 0;
	}
	handleServerInputPacket(*initScenePacket);
	if (_beginthread(listenToServer, 0, this) == static_cast<uintptr_t>(-1)) {
		log->error("Could not start the server listener");
		closesocket(network->ConnectSocket);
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
		logger()->error("Error sending to server; closing connection");
		closesocket(network->ConnectSocket);
		return;
	}
	
	Window_static::playTimeup();

	const auto packet = waitForPhase(START_PREP_PHASE);
	const bool finished = packet->packetType == START_END_GAME_PHASE;
	const int completedRound = round_number;
	char* data = packet->data;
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
		logger()->error("Error sending to server; closing connection");
		closesocket(network->ConnectSocket);
		return;
	}
	
	const auto packet = waitForPhase(START_KILL_PHASE);
	Serialization::deserializeLeaderBoard(packet->data, leaderBoard, killstreak_data);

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


/*
	After character selection wait for server to inititate game info scene. 
	Display associated data for player and wait for server to send end of game 
	info packet.
*/
void ClientGame::gameInfoScene()
{

	// block until server initiates start game info scene
	const auto packet = network->receivePacket();
	if (!packet || packet->packetType != GAME_INFO_PHASE) {
		logger()->error("Expected game information after class selection");
		exit(EXIT_FAILURE);
	}

	logger()->info("Starting game info scene!");

	glfwSetCharCallback(window, nullptr);
	glfwSetKeyCallback(window, nullptr);
	const auto deadline = Clock::now() + chrono::seconds(15);
	while (!isLocalMatch() && Clock::now() < deadline) {
		const int seconds = 1 + chrono::duration_cast<chrono::seconds>(deadline - Clock::now()).count();
		Window_static::scene->renderSkillInfo(window, seconds);
		if (glfwWindowShouldClose(window)) exit(EXIT_SUCCESS);
		Sleep(16);
	}


	if (network->sendToServer(createGameInfoPacket()) != sizeof(ClientInputPacket)) {
		logger()->error("Could not confirm game information");
		exit(EXIT_FAILURE);
	}
}


/*
	Called to switch from Lobby -> kill -> prep -> etc..
*/
int ClientGame::switchPhase() {
	auto log = logger();
	switch (currPhase)
	{
		case LOBBY: 

			// wait for game_info to start & end
			gameInfoScene();

			// launch thread to listen for incoming packets
			if (waitingInitScene() == 0)
				return 0;

			currPhase = KILL;
			std::chrono::seconds secKill0(KILLPHASE_TIME);
			prepareTimer = nanoseconds(secKill0);
			break;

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
		closesocket(network->ConnectSocket);
		return;
	}

	// GAME STARTING ******************************************************
	// This part will run after all players have selected their characters!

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
		if (sendCharacterSelection(spectating() ? "Ember" : "Player", lobbyClass) != 1 || !switchPhase()) {
			log->error("Could not start local match");
			exit(EXIT_FAILURE);
		}
	}

	// Loop while GLFW window should stay open
	while (!glfwWindowShouldClose(window))
	{
		// Lobby Phase
		if (currPhase == ClientStatus::LOBBY) {
			Window_static::display_callback(window);
		}
		else if (currPhase == ClientStatus::KILL) {

			// Kill Phase
			auto start = Clock::now();
			
			ServerInputQueue inputPackets;
			{
				lock_guard<mutex> lock(queueLock);
				if (disconnected && serverPackets.empty()) {
					log->error("Lost the server connection during combat");
					exitCode = EXIT_FAILURE;
					break;
				}
				inputPackets.swap(serverPackets);
			}
			while (!inputPackets.empty()) {
				handleServerInputPacket(*inputPackets.front());
				inputPackets.pop();
			}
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
			auto start = Clock::now();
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

int ClientGame::sendCharacterSelection(string username, ArcheType character) {
	auto log = logger();
	int iResult = 0;				// return value

	log->info("Sending character selection to server: Username {}, ArcheType {}", username, character);

	// create character selection packet & send to server
	ClientSelectionPacket selection_packet{CHAR_SELECT, {}, character};
	if (username.size() >= sizeof(selection_packet.username)) {
		log->error("Player name exceeds the character selection limit");
		return -1;
	}
	memcpy(selection_packet.username, username.data(), username.size());
	iResult = network->sendToServer(selection_packet);	// send

																// error?
	if (iResult != sizeof(ClientSelectionPacket))
	{
		log->error("Failure sending packet, only sent {} of {} bytes", iResult, sizeof(ClientSelectionPacket));
		network->closeSocket();
		return -1;
	}

	auto char_select_packet = network->receivePacket();
	if (!char_select_packet) {
		log->error("Disconnected during character selection");
		return -1;
	}
	int sz = char_select_packet->size;

	if (sz == 1) {
		Window_static::initialize_skills(character);
		return 1; 
	}

	return 0;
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
	return createClientInputPacket(INIT_CONN, NULL_POINT, -1);
}

ClientInputPacket ClientGame::createGameInfoPacket() {
	return createClientInputPacket(START_GAME_INFO, NULL_POINT, -1);
}

/*
	Delegates to function corresponding to packet-type. Handles each specific 
	packet accordingly.
*/
void ClientGame::handleServerInputPacket(ServerInputPacket& packet) {
	switch (packet.packetType) {
	case INIT_SCENE:
		client_id = Window_static::scene->handleInitScenePacket(packet.data);
		break;
	case UPDATE_SCENE_GRAPH:
		Window_static::scene->handleServerTickPacket(packet);
		break;
	default:
		break;
	}
}
