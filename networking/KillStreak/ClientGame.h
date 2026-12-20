#pragma once
#include <winsock2.h>
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include "ClientNetwork.hpp"
#include "Logger.hpp"
#include "CoreTypes.hpp"
#include "PlayerData.hpp"
#include <queue>
#include <condition_variable>
#include <mutex>

typedef enum { LOBBY, KILL, PREPARE, FINAL, SUMMARY } ClientStatus;
class ClientGame {
public:
	ClientGame(string host, string port, int char_select_time);
	//~ClientGame(void);

	ClientNetwork * network;
	nanoseconds prepareTimer;
	LeaderBoard* leaderBoard;
	int round_number;
	int client_id;
	list<int>* killstreak_data;
	unsigned int cheatingPoints = 0;
	ArcheType previousPick = NONE;
	int previousStake = 0;
	ArcheType lobbyClass = MAGE;
	ArcheType replayClass = NONE;
	int exitCode = 0;
	bool previewing = false;
	bool confirmClass = false;
	bool editingName = false;
	bool toggleNameFocus = false;
	bool showControls = false;
	int practiceHits[TOTAL_ROUNDS] = {};
	int practiceDeaths[TOTAL_ROUNDS] = {};

	void run();
	int join_game();
	void handleServerInputPacket(ServerInputPacket& packet);
	int sendCharacterSelection(string username, ArcheType character);
	int waitingInitScene();
	int switchPhase();
	void endKillPhase();
	void endPrepPhase();
	void gameInfoScene();

	// initialize packet 
	ClientInputPacket createClientInputPacket(InputType type, Point finalLocation, int skill_id);
	ClientInputPacket createMovementPacket(Point newLocation);
	ClientInputPacket createSkillPacket(Point destLocation, int skill_id);
	ClientInputPacket createRespawnPacket();
	ClientInputPacket createInitPacket();
	ClientInputPacket createGameInfoPacket();
	ClientInputPacket createEndKillPhasePacket();
protected:
	static void listenToServer(void* arg);
	std::unique_ptr<ServerInputPacket> waitForPhase(ServerPacketType expected);
	ClientStatus currPhase = LOBBY;
	int char_select_time;				// time allotted to make character selection
	ServerInputQueue serverPackets;
	std::mutex queueLock;
	std::condition_variable packetReady;
	bool disconnected = false;
	vector<int> cooldown_times;

	friend class ClientScene;

};