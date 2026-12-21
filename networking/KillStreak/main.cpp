#include "main.h"
#include "../../rendering/ClientScene.h"
#include "nlohmann\json.hpp"
#include <stdlib.h>
#include <fstream>
#include <string>
#include <iphlpapi.h>

#pragma comment(lib, "Iphlpapi.lib")

#define SERVER_CONF "../../networking/KillStreak/server_config.json"
#define CLIENT_CONF "../../networking/KillStreak/client_config.json"

using json = nlohmann::json;
using namespace std;

ServerGame * server = nullptr;
ClientGame * client = nullptr;
MatchMode matchMode = MatchMode::Network;
static string menuSignal;

void notifyMenuReady() {
	if (menuSignal.empty()) return;
	HANDLE ready = OpenEventA(EVENT_MODIFY_STATE, FALSE, menuSignal.c_str());
	if (!ready || !SetEvent(ready)) {
		fprintf(stderr, "Could not notify the startup menu.\n");
		exit(EXIT_FAILURE);
	}
	CloseHandle(ready);
}


// launch initialized server (called by new thread)
void run_server_thread(void *arg)
{
	server->launch();
}


// initialize and run server
void init_server(bool background, const string& address = "", const string& service = "", const char* launchClient = nullptr)
{
	// parse config
	ifstream json_file(SERVER_CONF);
	json jsonObjs = json::parse(json_file);
	auto obj = jsonObjs["server"];

	// get host & port
	string host = address.empty() ? obj["host"].get<string>() : address;
	string port = service.empty() ? obj["port"].get<string>() : service;

	// get tick_rate & convert to double
	string str_tick_rate = obj["tick_rate"];
	double tick_rate = atof(str_tick_rate.c_str());

	logger()->info("Launching Killstreak server");
	server = new ServerGame(host, port, tick_rate);
	if (!menuSignal.empty()) {
		server->stopEvent = OpenEventA(SYNCHRONIZE, FALSE, (menuSignal + "-stop").c_str());
		if (!server->stopEvent) {
			fprintf(stderr, "Could not open the menu's session control.\n");
			exit(EXIT_FAILURE);
		}
		notifyMenuReady();
	}

	if (launchClient) {
		// Keep the room alive if the hosting player closes just their game window.
		const string endpoint = host + ":" + port;
		const auto handle = _spawnl(_P_NOWAIT, launchClient, "CSE125G3.exe", "client", endpoint.c_str(), nullptr);
		if (handle == -1) {
			perror("Could not start the host player");
			exit(EXIT_FAILURE);
		}
		CloseHandle(reinterpret_cast<HANDLE>(handle));
	}
	if (!background)
	{
		server->launch();
		if (server->stopEvent) CloseHandle(server->stopEvent);
	}
	else					// multi-threaded
	{
		_beginthread(run_server_thread, 0, 0);
	}

}


// initialize and run client
void init_client(ArcheType replay = NONE, const string& address = "", const string& service = "", bool canRejoin = false)
{

	// parse config
	ifstream json_file(CLIENT_CONF);
	json jsonObjs = json::parse(json_file);
	auto obj = jsonObjs["client"];

	// get host & port
	string host = address.empty() ? obj["host"].get<string>() : address;
	string port = service.empty() ? obj["port"].get<string>() : service;

	// get character selection time
	obj = jsonObjs["game"];
	string str_cst = obj["char_select_time"];
	int char_select_time = stoi(str_cst);		// convert to int

	logger()->info("Launching Killstreak client");
	client = new ClientGame(host, port, char_select_time);
	client->replayClass = replay;
	client->canRejoin = canRejoin;
	client->run();

}


string suggestedHostAddress() {
	// Suggest a private adapter only. The player can override it before hosting.
	ULONG bytes = 15 * 1024;
	vector<unsigned char> buffer(bytes);
	for (;;) {
		auto* adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
		const auto status = GetAdaptersAddresses(AF_INET,
			GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
			nullptr, adapters, &bytes);
		if (status == ERROR_BUFFER_OVERFLOW) {
			buffer.resize(bytes);
			continue;
		}
		if (status != NO_ERROR) {
			logger()->warn("Cannot suggest a local address: {}", status);
			return {};
		}
		for (auto* adapter = adapters; adapter; adapter = adapter->Next) {
			if (adapter->OperStatus != IfOperStatusUp) continue;
			for (auto* entry = adapter->FirstUnicastAddress; entry; entry = entry->Next) {
				const auto& ip = reinterpret_cast<const sockaddr_in*>(entry->Address.lpSockaddr)->sin_addr.S_un.S_un_b;
				if (ip.s_b1 == 10 || (ip.s_b1 == 172 && ip.s_b2 >= 16 && ip.s_b2 <= 31) ||
					(ip.s_b1 == 192 && ip.s_b2 == 168) || (ip.s_b1 == 100 && ip.s_b2 >= 64 && ip.s_b2 <= 127))
					return to_string(ip.s_b1) + "." + to_string(ip.s_b2) + "." + to_string(ip.s_b3) + "." + to_string(ip.s_b4);
			}
		}
		return {};
	}
}

bool parseLobbyAddress(const string& endpoint, string& host, string& port) {
	const auto colon = endpoint.find(':');
	host = endpoint.substr(0, colon);
	port = colon == string::npos ? "6666" : endpoint.substr(colon + 1);
	return !host.empty() && host.size() <= 253 && host != "0.0.0.0" &&
		host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-") == string::npos &&
		!port.empty() && port.size() <= 5 && port.find_first_not_of("0123456789") == string::npos &&
		stoi(port) > 0 && stoi(port) <= 65535;
}

int main(int argc, char** argv) {
	initLogging();
	auto log = logger();

	if (argc == 1 || (argc == 2 && string(argv[1]) == "menu"))
		return Window_static::scene->runStartMenu(argv[0]);

	if (argc == 4 && (string(argv[1]) == "server" || string(argv[1]) == "join")) {
		menuSignal = argv[3];
		--argc;
	}
	if (argc != 2 && argc != 3)
	{
		cerr << "Invalid number of arguments" << endl;
		return EX_USAGE;
	}


	std::string arg = argv[1];
	if (arg == "host" || arg == "join" || arg == "server" || arg == "client" || arg == "multi") {
		string endpoint = argc == 3 ? argv[2] : "";
		if (endpoint.empty() && (arg == "join" || arg == "host")) {
			cout << (arg == "host" ? "This PC's LAN or VPN IPv4 address" : "Lobby address")
				<< " (host:port, default port 6666): " << flush;
			if (!getline(cin, endpoint) || endpoint.empty()) return EX_USAGE;
		}
		string host, port;
		if (!endpoint.empty() && !parseLobbyAddress(endpoint, host, port)) {
			cerr << "Use an IPv4 address or hostname and a port from 1 to 65535." << endl;
			return EX_USAGE;
		}
		if (arg == "host" || arg == "multi") init_server(false, host, port, argv[0]);
		else if (arg == "server") init_server(false, host, port);
		else init_client(NONE, host, port, arg == "join" && std::getenv("KILLSTREAK_LAUNCHER"));
		return 0;
	}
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
	if (arg == "local" || arg == "practice" || arg == "spectate")
	{
		if (arg == "local") matchMode = MatchMode::Arena;
		if (arg == "practice") matchMode = MatchMode::Practice;
		if (arg == "spectate") matchMode = MatchMode::Spectate;
		init_server(true);
		init_client(replay);
	}
	else
	{
		log->error("Expected host, join, server, client, multi, local, practice, or spectate");
		return EX_USAGE;
	}


	return 0;
}
