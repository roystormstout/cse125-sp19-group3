#pragma once
#ifndef SURFSTORESERVER_HPP
#define SURFSTORESERVER_HPP

#include "INIReader.h"
#include "logger.hpp"
#include "ServerNetwork.hpp"
#include "CoreTypes.hpp"
#include "../../ServerScene.h"
#include <string>
#include <vector>
#include <mutex>
#include <bitset>
#include <deque>

using namespace std;

/*
Contains meta data for client passed to client thread.
*/
typedef struct {

	// client id
	unsigned int id;				

	ClientThreadQueue packets;
	mutex queueLock;

	ClientThreadQueue drain() {
		ClientThreadQueue batch;
		lock_guard<mutex> lock(queueLock);
		packets.swap(batch);
		return batch;
	}

	// Server network pointer
	ServerNetwork* network;

	// pointers to servers maps
	unordered_map<unsigned int, Skill> *skill_map_ptr;					
	unordered_map<ArcheType, int> *selected_chars_map_ptr;
	unordered_map<unsigned int, PlayerMetadata*> *playerMetadatas_ptr;		
	unordered_map<ArcheType, vector<unsigned int>> *archetype_skillset_ptr;

	// selected character mapping pointer & corresponding lock
	mutex* char_lock;


} client_data;

class ServerGame {
public:
	ServerGame(string host, string port, double tick_rate);

	void launch();

	void game_match();

	int updateKillPhase();

	int updatePreparePhase();

	void launch_client_threads();

	int round_number = 1;

protected:
	double tick_rate;

	deque<client_data> client_data_list;
	bitset<ARENA_SIZE> readyClients;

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
	mutex* char_select_lock;				// lock for character selection

	void resetValuesPreKillPhase();			// reset values before next kill phase
	void readMetaDataForSkills();

	// create packet for server to send to client
	ServerInputPacket createServerPacket(ServerPacketType type, int temp, char* data);
	ServerInputPacket createInitScenePacket(unsigned int playerId, unsigned int playerRootid);
	ServerInputPacket createStartEndPhasePacket();
	ServerInputPacket createStartPrepPhasePacket();
	ServerInputPacket createStartKillPhasePacket();
	ServerInputPacket createServerTickPacket();
	ServerInputPacket createWelcomePacket();
	ServerInputPacket createCharSelectPacket(char* data, int size);
	
	void calculateRoundInvestment(vector<ArcheType> round_winners);
	void handleClientInputPacket(const ClientInputPacket& packet, int client_id);
	void handleKingOfTheHill();

	friend class ScenePlayer;
};

#endif // SURFSTORESERVER_HPP