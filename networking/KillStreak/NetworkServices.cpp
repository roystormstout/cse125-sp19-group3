#include "NetworkServices.hpp"
#include <mstcpip.h>
#include "Logger.hpp"

void NetworkServices::configure(SOCKET socket) {
	const BOOL enabled = TRUE;
	const DWORD sendTimeout = 750;
	tcp_keepalive keepalive{1, 6000, 1000};
	DWORD bytes = 0;
	if (setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&enabled), sizeof(enabled)) ||
		setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&sendTimeout), sizeof(sendTimeout)) ||
		WSAIoctl(socket, SIO_KEEPALIVE_VALS, &keepalive, sizeof(keepalive), nullptr, 0, &bytes, nullptr, nullptr))
		logger()->warn("Could not set connection options: {}", WSAGetLastError());
}

int NetworkServices::sendMessage(SOCKET curSocket, const char* message, int messageSize)
{
	int sent = 0;
	while (sent < messageSize) {
		const int count = send(curSocket, message + sent, messageSize - sent, 0);
		if (count <= 0) return SOCKET_ERROR;
		sent += count;
	}
	return sent;
}

int NetworkServices::receiveMessage(SOCKET curSocket, char * buffer, int bufSize)
{
	return recv(curSocket, buffer, bufSize, 0);
}