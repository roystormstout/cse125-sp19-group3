#pragma once
#include "NetworkServices.hpp"
#include "CoreTypes.hpp"
#include <ws2tcpip.h>

#pragma comment(lib, "Ws2_32.lib")

// Only the server tick owns sockets. Keep partial TCP frames between polls.
class ServerNetwork {
	struct Connection {
		SOCKET socket = INVALID_SOCKET;
		ClientInputPacket packet{};
		int received = 0;
		ULONGLONG accepted = 0;
	};
	Connection peers[ARENA_SIZE];
	Connection pendingRejections[ARENA_SIZE];
	static bool readFrame(Connection& peer);
	static void closeConnection(Connection& peer);
	void rejectPending(bool lobbyOpen);
	SOCKET listener = INVALID_SOCKET;
public:
	ServerNetwork(PCSTR host, PCSTR port);
	~ServerNetwork();
	void acceptPending(bool lobbyOpen);
	bool connected(unsigned id) const { return peers[id].socket != INVALID_SOCKET; }
	bool handshakeExpired(unsigned id) const { return GetTickCount64() - peers[id].accepted > 10000; }
	void closeClientSocket(unsigned id);
	bool receivePacket(unsigned id, ClientInputPacket& packet);
	bool sendToClient(unsigned id, const ServerInputPacket& packet);
	void broadcastSend(const ServerInputPacket& packet);
};
