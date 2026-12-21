#pragma once
#include <winsock2.h>
#include "NetworkServices.hpp"
#include <ws2tcpip.h>
#include "Logger.hpp"
#include "CoreTypes.hpp"

#pragma comment (lib, "Ws2_32.lib")

class ClientNetwork {
public:
	int iResult;
	SOCKET ConnectSocket;

	ClientNetwork(PCSTR host, PCSTR serverPort);
	~ClientNetwork();

	// Serialize packet & send to server
	int sendToServer(const ClientInputPacket& packet);

	// receive data from server then deserialize into ServerInputPacket struct 
	std::unique_ptr<ServerInputPacket> receivePacket();

	// receive data from server into buffer
	bool receiveData(char* recvbuf, int size);

	void closeSocket();
};

