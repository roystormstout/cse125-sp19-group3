#pragma once
#include <winsock2.h>
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include "ClientNetwork.hpp"
#include "Logger.hpp"
#include "CoreTypes.hpp"
#include "PlayerData.hpp"
#include <queue>
#include <mutex>

typedef enum { LOBBY, KILL, PREPARE, FINAL, SUMMARY, ROUND_WAIT, SHOP_WAIT, LOST } ClientStatus;
class ClientGame {
public:
	ClientGame(string host, string port, int char_select_time);
	//~ClientGame(void);

	ClientNetwork * network;
	nanoseconds prepareTimer{};
	LeaderBoard* leaderBoard;
	int round_number;
	int client_id = -1;
	string address;
	LobbyState lobby;
	bool pending = false;
	bool promoted = false;
	bool canRejoin = false;
	bool taken(ArcheType type) const {
		for (const auto& slot : lobby.slots) if (slot.type == type) return true;
		return false;
	}
	void stepClass(int direction);
	bool inRoom() const { return client_id >= 0 && lobby.slots[client_id].type != NONE; }
	bool canStart() const { return client_id == lobby.host && lobby.canStart(); }
	void lobbyAction(InputType type);
	ClientStatus phase() const { return currPhase; }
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
	void sendCharacterSelection(const string& username, ArcheType character);
	int switchPhase();
	void endKillPhase();
	void sendShop(bool ready);
	void finishRound(ServerInputPacket& packet);
	void beginRound(ServerInputPacket& packet);

	// initialize packet 
	ClientInputPacket createClientInputPacket(InputType type, Point finalLocation, int skill_id);
	ClientInputPacket createMovementPacket(Point newLocation);
	ClientInputPacket createSkillPacket(Point destLocation, int skill_id);
	ClientInputPacket createRespawnPacket();
	ClientInputPacket createInitPacket();
	ClientInputPacket createEndKillPhasePacket();
protected:
	static void listenToServer(void* arg);
	void connectionLost();
	ClientStatus currPhase = LOBBY;
	int char_select_time;				// time allotted to make character selection
	ServerInputQueue serverPackets;
	std::mutex queueLock;
	bool disconnected = false;
	vector<int> cooldown_times;

	friend class ClientScene;

};