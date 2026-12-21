#include "ServerNetwork.hpp"
#include "Logger.hpp"
#include <cstdio>
#include <cstdlib>

static bool readable(SOCKET socket) {
	fd_set sockets;
	FD_ZERO(&sockets);
	FD_SET(socket, &sockets);
	timeval timeout{};
	const int result = select(0, &sockets, nullptr, nullptr, &timeout);
	if (result == SOCKET_ERROR) logger()->error("Socket poll failed: {}", WSAGetLastError());
	return result != 0;
}

ServerNetwork::ServerNetwork(PCSTR host, PCSTR port) {
	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2,2), &wsa)) {
		fprintf(stderr, "Could not initialize Windows networking.\n");
		exit(EXIT_FAILURE);
	}
	addrinfo hints{}, *address = nullptr;
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = IPPROTO_TCP;
	if (getaddrinfo(host, port, &hints, &address)) {
		fprintf(stderr, "Cannot resolve %s. Enter this PC's IPv4 address.\n", host);
		exit(EXIT_FAILURE);
	}
	listener = WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, nullptr, 0, WSA_FLAG_NO_HANDLE_INHERIT);
	if (listener == INVALID_SOCKET || ::bind(listener, address->ai_addr, int(address->ai_addrlen)) ||
		listen(listener, SOMAXCONN)) {
		fprintf(stderr, "Cannot host at %s:%s. Check the local address and whether the port is in use.\n", host, port);
		exit(EXIT_FAILURE);
	}
	freeaddrinfo(address);
	if (!isLocalMatch()) {
		printf("Lobby: %s:%s. Keep this server open until the match ends.\n", host, port);
		fflush(stdout);
	}
}

ServerNetwork::~ServerNetwork() {
	for (unsigned id = 0; id < ARENA_SIZE; ++id) closeClientSocket(id);
	closesocket(listener);
	WSACleanup();
}

void ServerNetwork::acceptPending(bool lobbyOpen) {
	if (!readable(listener)) return;
	const SOCKET socket = accept(listener, nullptr, nullptr);
	if (socket == INVALID_SOCKET) {
		logger()->error("Could not accept player: {}", WSAGetLastError());
		return;
	}
	NetworkServices::configure(socket);
	if (lobbyOpen) {
		for (int id = 0; id < clientCount(); ++id) {
			if (connected(id)) continue;
			peers[id].socket = socket;
			peers[id].accepted = GetTickCount64();
			return;
		}
	}
	ServerInputPacket full{};
	full.packetType = lobbyOpen ? ROOM_FULL : MATCH_RUNNING;
	// Read the join request before closing so Winsock delivers the rejection rather than a reset.
	const DWORD timeout = 250;
	setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
	ClientInputPacket request{};
	recv(socket, reinterpret_cast<char*>(&request), sizeof(request), 0);
	NetworkServices::sendMessage(socket, reinterpret_cast<const char*>(&full), SERVER_HEADER_BYTES);
	shutdown(socket, SD_SEND);
	closesocket(socket);
}

void ServerNetwork::closeClientSocket(unsigned id) {
	if (connected(id)) closesocket(peers[id].socket);
	peers[id] = Connection{};
}

bool ServerNetwork::receivePacket(unsigned id, ClientInputPacket& packet) {
	auto& peer = peers[id];
	if (!connected(id) || !readable(peer.socket)) return false;
	const int bytes = recv(peer.socket, reinterpret_cast<char*>(&peer.packet) + peer.received,
		int(sizeof(peer.packet)) - peer.received, 0);
	if (bytes <= 0) {
		logger()->info("Player {} left the connection", id);
		closeClientSocket(id);
		return false;
	}
	peer.received += bytes;
	if (peer.received != sizeof(peer.packet)) return false;
	packet = peer.packet;
	peer.received = 0;
	return true;
}

bool ServerNetwork::sendToClient(unsigned id, const ServerInputPacket& packet) {
	if (!connected(id)) return false;
	const int bytes = SERVER_HEADER_BYTES + packet.size;
	if (NetworkServices::sendMessage(peers[id].socket, reinterpret_cast<const char*>(&packet), bytes) == bytes)
		return true;
	logger()->error("Send to player {} failed: {}", id, WSAGetLastError());
	closeClientSocket(id);
	return false;
}

void ServerNetwork::broadcastSend(const ServerInputPacket& packet) {
	for (unsigned id = 0; id < ARENA_SIZE; ++id)
		if (connected(id)) sendToClient(id, packet);
}
