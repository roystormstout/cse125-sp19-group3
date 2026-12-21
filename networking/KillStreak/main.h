#ifndef _MAIN_H_
#define _MAIN_H_

#include <stdlib.h>
#include <stdio.h>
#include <iostream>
#include <process.h>

#include "logger.hpp"
#include "sysexits.h"
#include "INIReader.h"
#include "ClientGame.h"
#include "ServerGame.hpp"

void setup_opengl_settings();
bool parseLobbyAddress(const std::string& endpoint, std::string& host, std::string& port);
std::string suggestedHostAddress();
void notifyMenuReady();

#endif