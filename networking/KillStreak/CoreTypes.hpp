#pragma once
#include <glm/glm.hpp>
#include <chrono>
#include <cstddef>
#include <memory>
#include <queue>
#include <string>


enum class MatchMode { Network, Arena, Practice, Spectate };
extern MatchMode matchMode;
constexpr int ARENA_SIZE = 4;
constexpr int PRACTICE_TARGET = 1;
constexpr int PRACTICE_SIZE = 2;
constexpr int PRACTICE_GOAL = 3;
struct PracticeShot {
	bool warning = false;
	glm::vec3 destination{0.0f};
};
struct ArenaTell {
	glm::vec3 end{0};
	float progress = 0;
	int slot = -1;
};
inline bool isPractice() { return matchMode == MatchMode::Practice; }
inline bool spectating() { return matchMode == MatchMode::Spectate; }
inline bool isArena() { return !isPractice(); }
inline bool isLocalMatch() { return matchMode != MatchMode::Network; }
inline int clientCount() { return isLocalMatch() ? 1 : ARENA_SIZE; }
#define GAME_SIZE (isPractice() ? PRACTICE_SIZE : ARENA_SIZE)
#define NULL_POINT				Point(0.0,0.0,0.0)

#define SERVER_TICK_PACKET_SIZE 10000
#define END_PHASE_PACKET_SIZE   512

#define KILLPHASE_TIME			90			// duration of kill phase
#define PREPHASE_TIME			45			// duration of prepare phase
#define ENDGAME_TIME			5			// duration of end of game 
#define TOTAL_ROUNDS			5			// total rounds to be played in game
#define TIMER_COUNTDOWN         10          // when the countdown tick sound should start playing

inline int combatSeconds(int round) {
	return KILLPHASE_TIME + (round == TOTAL_ROUNDS ? 30 : 0);
}

#define BASE_GOLD		 5		// gold given at start of each round
#define GOLD			 5		// gold awarded per kill
#define GOLD_MULTIPLIER  3		// number of kills in killstreak before next bonus
#define LOSESTREAK_BONUS 2		// gold awarded for losestreak
#define KOTH_GOLD	 	 1		// gold awarded to kings/queens of the hill

typedef glm::vec3 Point;

// Measured on the ground from the landing point to the player's feet.
constexpr float METEOR_RADIUS = 4.0f;
constexpr float HILL_LEFT = 55, HILL_TOP = 10, HILL_RIGHT = 110, HILL_BOTTOM = 50;

typedef enum {INIT_CONN, CHAR_SELECT, MOVEMENT, SKILL, RESPAWN,
				END_KILL_PHASE, END_PREP_PHASE, START_GAME_INFO, STOP_MOVING, UNREADY, SHOP_UPDATE } InputType;

typedef enum { WELCOME, INIT_SCENE, UPDATE_SCENE_GRAPH, 
				CHAR_SELECT_PHASE, START_PREP_PHASE, START_KILL_PHASE, 
				START_END_GAME_PHASE, GAME_INFO_PHASE, ROOM_STATE, ROOM_FULL, WRONG_VERSION,
				CLASS_TAKEN, BOT_TAKEOVER, MATCH_RUNNING } ServerPacketType;

typedef enum { HUMAN, MAGE, ASSASSIN, WARRIOR, KING, NONE } ArcheType;

enum AnimationType { idle, run, evade, projectile, skill_1, skill_2, die, spawn };
constexpr float CAST_RELEASE_SECONDS = 0.12f;

struct CombatFeedback {
	Point goal{0};
	unsigned moveSequence = 0;
	int killer = -1;
	int skill = -1;
	int casts[ARENA_SIZE] = {-1, -1, -1, -1};
};

constexpr int PROTOCOL_VERSION = 3;
enum LaunchResult {
	LOBBY_UNREACHABLE = 50, LOBBY_FULL, LOBBY_INCOMPATIBLE, LOBBY_STARTED, LOBBY_TIMEOUT, LOBBY_UNKNOWN
};

struct ShopState {
	int round = 0;
	int gold = 0;
	unsigned levels[4]{};
	int stake = 0;
	ArcheType pick = NONE;
	unsigned purchasedPoints = 0;
};
static_assert(sizeof(ShopState) <= END_PHASE_PACKET_SIZE, "Shop update exceeds packet capacity");
constexpr int USERNAME_BYTES = 16;
struct LobbySlot {
	bool connected = false;
	ArcheType type = NONE;
	char name[USERNAME_BYTES]{};
};
struct LobbyState {
	int host = -1;
	LobbySlot slots[ARENA_SIZE];

	bool canStart() const {
		if (host < 0) return false;
		for (const auto& slot : slots)
			if (slot.connected && slot.type == NONE) return false;
		return true;
	}
};

/*
	Packet sent from the client to the server.
*/
typedef struct {
	InputType inputType;
	Point finalLocation;
	int skill_id; // indexes to which skill to access
	int size;
	char data[END_PHASE_PACKET_SIZE];
} ClientInputPacket;


/*
	Packet sent from the server to the client.
*/
typedef struct {
	ServerPacketType packetType;
	int size;
	char data[SERVER_TICK_PACKET_SIZE];
} ServerInputPacket;
constexpr int SERVER_HEADER_BYTES = offsetof(ServerInputPacket, data);


typedef std::chrono::high_resolution_clock Clock;
typedef std::chrono::nanoseconds nanoseconds;
typedef std::chrono::duration<double> dsec;

using ClientInputQueue = std::queue<ClientInputPacket>;
// queue for clients incoming packets from server (client)
using ServerInputQueue = std::queue<std::unique_ptr<ServerInputPacket>>;