#pragma once
#ifndef SURFSTORESERVER_HPP
#define SURFSTORESERVER_HPP

#include "INIReader.h"
#include "logger.hpp"
#include "ServerNetwork.hpp"
#include "CoreTypes.hpp"
#include "../../rendering/ServerScene.h"
#include "../../rendering/Serialization.h"
#include <string>
#include <vector>
#include <bitset>

using namespace std;

class ServerGame {
public:
	ServerGame(string host, string port, double tick_rate);

	void launch();

	bool game_match();

	int updateKillPhase();

	int updatePreparePhase();

	int round_number = 1;
	HANDLE stopEvent = nullptr;

protected:
	bool stopping() const { return stopEvent && WaitForSingleObject(stopEvent, 0) == WAIT_OBJECT_0; }
	double tick_rate;

	LobbyState lobby;
	bitset<ARENA_SIZE> humans;
	bitset<ARENA_SIZE> readyClients;
	std::chrono::steady_clock::time_point deadline;
	ShopState shop[ARENA_SIZE];
	bool sendRoster();
	void pollPlayers();
	ClientInputQueue inputs[ARENA_SIZE];

	LeaderBoard* leaderBoard;
  
	unordered_map<unsigned int, Skill> *skill_map;								// Map ArchType to list of skills
	unordered_map<unsigned int, PlayerMetadata*> *playerMetadatas;				// map client_id to player meta_data
	unordered_map<ArcheType, int> *selected_characters;							// Map selected character to client_id
	unordered_map<ArcheType, vector<unsigned int>> *archetype_skillset;

	vector<int> archetypes;					// list of all client archetypes indexed by client id
	vector<string> usernames;				// list of all client usernames indexed by client id
	vector<int> kingsOfTheHill;				// track which players have stayed on the hill

	ServerScene * scene;
	ServerNetwork* network;					// ptr to servers network

	void resetValuesPreKillPhase();			// reset values before next kill phase
	void readMetaDataForSkills();

	// create packet for server to send to client
	ServerInputPacket createServerPacket(ServerPacketType type, int temp, char* data);
	ServerInputPacket createInitScenePacket(unsigned int playerId, unsigned int playerRootid);
	ServerInputPacket createStartEndPhasePacket();
	ServerInputPacket createStartPrepPhasePacket();
	ServerInputPacket createStartKillPhasePacket();
	ServerInputPacket createServerTickPacket();
	
	void calculateRoundInvestment(vector<ArcheType> round_winners);
	void handleClientInputPacket(const ClientInputPacket& packet, int client_id);
	void handleKingOfTheHill();

	friend class ScenePlayer;
};

#endif // SURFSTORESERVER_HPP