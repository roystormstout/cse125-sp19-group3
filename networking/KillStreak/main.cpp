#include "main.h"
#include "nlohmann\json.hpp"
#include <stdlib.h>
#include <fstream>
#include <string>

#define SERVER_CONF "../../networking/KillStreak/server_config.json"
#define CLIENT_CONF "../../networking/KillStreak/client_config.json"

using json = nlohmann::json;
using namespace std;

ServerGame * server = nullptr;
ClientGame * client = nullptr;
MatchMode matchMode = MatchMode::Network;


// launch initialized server (called by new thread)
void run_server_thread(void *arg)
{
	server->launch();
}


// initialize and run server
void init_server(int multi=0)
{
	// parse config
	ifstream json_file(SERVER_CONF);
	json jsonObjs = json::parse(json_file);
	auto obj = jsonObjs["server"];

	// get host & port
	string host = obj["host"];
	string port = obj["port"];

	// get tick_rate & convert to double
	string str_tick_rate = obj["tick_rate"];
	double tick_rate = atof(str_tick_rate.c_str());

	logger()->info("Launching Killstreak server");
	server = new ServerGame(host, port, tick_rate);

	if (multi == 0)			// non multi-threaded	
	{
		server->launch();
	}
	else					// multi-threaded
	{
		_beginthread(run_server_thread, 0, 0);
	}

}


// initialize and run client
void init_client(ArcheType replay = NONE)
{

	// parse config
	ifstream json_file(CLIENT_CONF);
	json jsonObjs = json::parse(json_file);
	auto obj = jsonObjs["client"];

	// get host & port
	string host = obj["host"];
	string port = obj["port"];

	// get character selection time
	obj = jsonObjs["game"];
	string str_cst = obj["char_select_time"];
	int char_select_time = stoi(str_cst);		// convert to int

	logger()->info("Launching Killstreak client");
	client = new ClientGame(host, port, char_select_time);
	client->replayClass = replay;
	client->run();

}


int main(int argc, char** argv) {
	initLogging();
	auto log = logger();

	if (argc != 2 && argc != 3)
	{
		cerr << "Invalid number of arguments" << endl;
		return EX_USAGE;
	}


	// NOTE: Once in production can make single config file for both server & client
	// Can then use 'enabled' to check if we should run server or client. 

	std::string arg = argv[1];
	ArcheType replay = NONE;
	if (argc == 3) {
		const string choice = argv[2];
		if ((arg != "local" && arg != "practice" && arg != "spectate") ||
			choice.size() != 1 || choice[0] < '1' || choice[0] > '4') {
			cerr << "Expected a local class number from 1 to 4" << endl;
			return EX_USAGE;
		}
		replay = static_cast<ArcheType>(choice[0] - '0');
	}
	if (arg == "server")	  // run the server
	{
		init_server();
	}
	else if (arg == "client") // run the client
	{
		init_client();
	}
	else if (arg == "multi" || arg == "local" || arg == "practice" || arg == "spectate")
	{
		if (arg == "local") matchMode = MatchMode::Arena;
		if (arg == "practice") matchMode = MatchMode::Practice;
		if (arg == "spectate") matchMode = MatchMode::Spectate;
		init_server(1);
		init_client(replay);
	}
	else
	{
		log->error("Expected server, client, multi, local, practice, or spectate");
		return EX_USAGE;
	}


	return 0;
}
