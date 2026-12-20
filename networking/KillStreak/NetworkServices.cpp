#include "NetworkServices.hpp"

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