#include "ClientNetwork.hpp"
#include "Logger.hpp"


ClientNetwork::ClientNetwork(PCSTR host, PCSTR serverPort) {
	auto log = logger();

	// create WSDATA object
	WSADATA wsaData;

	// socket
	ConnectSocket = INVALID_SOCKET;

	// holds address info for socket to connect to
	struct addrinfo* result = NULL, *ptr = NULL, hints;

	iResult = WSAStartup(MAKEWORD(2, 2), &wsaData);

	if (iResult != 0) {
		log->error("WSAStartup failed with error: {}", iResult);
		exit(EXIT_FAILURE);
	}

	// set address info
	ZeroMemory(&hints, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = IPPROTO_TCP; // TCP baby

	// resole server address and port
	iResult = getaddrinfo(host, serverPort, &hints, &result);

	if (iResult != 0) {
		log->error("getaddrinfo failed with error: {}", iResult);
		fprintf(stderr, "Cannot resolve %s. Check the lobby address.\n", host);
		WSACleanup();
		exit(LOBBY_UNKNOWN);
	}

	// Attempt to connect to an address until one succeeds
	for (ptr = result; ptr != NULL; ptr = ptr->ai_next) {
		ConnectSocket = socket(ptr->ai_family, ptr->ai_socktype, ptr->ai_protocol);
		if (ConnectSocket == INVALID_SOCKET) {
			log->error("socket failed with error: {}", WSAGetLastError());
			WSACleanup();
			exit(LOBBY_UNREACHABLE);
		}

		// Connect to server
		iResult = connect(ConnectSocket, ptr->ai_addr, (int)(ptr->ai_addrlen));
		if (iResult == 0) break;
		if (iResult == SOCKET_ERROR) {
			log->error("The server is down... did not connect: {}", WSAGetLastError());
			closesocket(ConnectSocket);
			ConnectSocket = INVALID_SOCKET;
		}
	}

	freeaddrinfo(result);
	if (ConnectSocket == INVALID_SOCKET) {
		fprintf(stderr, "Cannot connect to %s:%s. Check the address and that the host is online.\n", host, serverPort);
		log->error("Unable to connect to server!");
		WSACleanup();
		exit(LOBBY_UNREACHABLE);
	}

	// TODO: Should client block until connection is accepted? 

	log->info("Client connected on {}:{}", host, serverPort);


	NetworkServices::configure(ConnectSocket);
}


ClientNetwork::~ClientNetwork(void) {

}

void ClientNetwork::closeSocket() {
	closesocket(ConnectSocket);
}


int ClientNetwork::sendToServer(const ClientInputPacket& packet) {
	return NetworkServices::sendMessage(ConnectSocket, reinterpret_cast<const char*>(&packet), sizeof(packet));
}


/*
	Calls the receiveData function to receive a packet sized amount of data 
	from the client. On success will deserialize the data and return the packet. 

	-- Return deserialized packet from server, 0 on error
*/
std::unique_ptr<ServerInputPacket> ClientNetwork::receivePacket()
{
	auto packet = std::make_unique<ServerInputPacket>();
	if (!receiveData(reinterpret_cast<char*>(packet.get()), SERVER_HEADER_BYTES)) return nullptr;
	if (packet->size < 0 || packet->size > SERVER_TICK_PACKET_SIZE) {
		logger()->error("Invalid server packet size: {}", packet->size);
		return nullptr;
	}
	if (!receiveData(packet->data, packet->size)) return nullptr;
	return packet;
}


bool ClientNetwork::receiveData(char* recvbuf, int size)
{
	while (size > 0) {
		const auto bytes = recv(ConnectSocket, recvbuf, size, 0);
		if (bytes == SOCKET_ERROR) logger()->error("Receive failed: {}", WSAGetLastError());
		if (bytes <= 0) return false;
		recvbuf += bytes;
		size -= bytes;
	}
	return true;
}
