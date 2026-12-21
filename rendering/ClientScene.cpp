#include "ClientScene.h"
#include "nlohmann\json.hpp"
#include "GUILayout.h"
#include "CombatEffects.h"
#include "../networking/KillStreak/main.h"
#include "StartMenu.h"
#include <cstdlib>
#include <fstream>

#define MAX_VERTEX_BUFFER 512 * 1024
#define MAX_ELEMENT_BUFFER 128 * 1024

#define VULNERABLE -2
#define UNEVADE -1
#define EVADE_INDEX 0
#define PROJ_INDEX 1
#define OMNI_SKILL_INDEX 2
#define DIR_SKILL_INDEX 3
#define KING_SILENCE 33
#define UNSILENCE 34
#define END_SILENCE_HEMISPHERE 35
#define VISIBILITY 14
#define UNSPRINT 15
#define RESPAWN_TIME 3
#define TEXT_SHOW_TIME 3
#define INVINCIBILITY_TIME 1

using json = nlohmann::json;
struct nk_context * ctx;
struct nk_colorf bg = { 0.1f,0.1f,0.1f,1.0f };
static ClientScene clientScene;
ClientScene * Window_static::scene = &clientScene;
struct media media;
struct guiStatus guiStatuses;
GLuint loadTexture(const char * imagepath) {
	int width, height, n;
	// Actual RGB data
	unsigned char * data;

	data = stbi_load(imagepath, &width, &height, &n, STBI_rgb_alpha);
	if (!data) {
		if (!data) printf("[Particle]: failed to load image: %s", imagepath);
	}
	GLuint textureID;
	glActiveTexture(GL_TEXTURE0);
	glGenTextures(1, &textureID);

	// "Bind" the newly created texture : all future texture functions will modify this texture
	glBindTexture(GL_TEXTURE_2D, textureID);

	glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
	glGenerateMipmap(GL_TEXTURE_2D);
	stbi_image_free(data);
	return textureID;
}

void ClientScene::resetGUIStatus() {
	targetDown = false;
	meteorIncoming = false;
	impactUntil = moveMarkerUntil = hitUntil = 0;
	silenceCastAt = -1;
	std::fill(std::begin(castTime), std::end(castTime), -1.0);
	guiStatuses.deathCause.clear();
	lastAnimationFrame = glfwGetTime();
	std::fill(std::begin(arenaDead), std::end(arenaDead), false);
	std::fill(std::begin(arenaAttack), std::end(arenaAttack), ArenaTell{});
	steering = false;
	practiceShot.warning = false;
	keyboardAim = false;
	guiStatuses.betAmount = 0;
	guiStatuses.betTarget = NONE;
	guiStatuses.currPrepareLayout = 0;
	guiStatuses.shopCategory = 0;
	guiStatuses.killUpdates.clear();
	guiStatuses.killStreakUpdates.clear();
}

// Bake contact shadows and amber pools at the bases of the grave markers once.
static GLuint bakeGroundMask(const vector<Transform*>& scenery) {
	constexpr int size = 1024;
	vector<GLubyte> mask(size * size * 2, 0);
	for (const auto* object : scenery) {
		const int model = *object->model_ids.begin();
		const auto pos = Point(object->M[3]);
		const int x = int((pos.x + 48) * 4), z = int((pos.z + 64) * 4);
		const bool cover = model == 107;
		const bool lantern = cover || model == 109 || model == 111;
		const float spread = model == 104 || model == 111 ? 38.0f : 15.0f;
		for (int j = std::max(z-44,0); j <= std::min(z+44,size-1); ++j) {
			for (int i = std::max(x-44,0); i <= std::min(x+44,size-1); ++i) {
				const float dx = float(i-x), dz = float(j-z);
				const auto index = (j * size + i) * 2;
				const float shade = cover
					? 1 - glm::smoothstep(6.f, 12.f, std::max(abs(dx), abs(dz)))
					: 1 - glm::smoothstep(spread*.28f, spread, glm::length(glm::vec2(dx+3,dz-2)));
				mask[index] = std::max(mask[index], GLubyte(shade*255));
				if (lantern) {
					const float glow = 1 - glm::smoothstep(0.0f, cover ? 19.f : 38.f, glm::length(glm::vec2(dx,dz-5)));
					mask[index+1] = std::max(mask[index+1], GLubyte(glow*glow*(cover ? 115 : 220)));
				}
			}
		}
	}
	GLuint texture;
	glGenTextures(1, &texture);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, size, size, 0, GL_RG, GL_UNSIGNED_BYTE, mask.data());
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	return texture;
}

void ClientScene::initialize_objects(ClientGame * game, ClientNetwork * network, LeaderBoard* leaderBoard, 
	list<int>* killstreak_data)
{
	camera = new Camera();
	camera->SetAspect(static_cast<float>(width) / height);

	animationShader = new Shader(VERTEX_SHADER_PATH, FRAGMENT_SHADER_PATH);
	staticShader = new Shader(TOON_VERTEX_SHADER_PATH, TOON_FRAGMENT_SHADER_PATH);
	particleShader = new Shader(PARTICLE_VERTEX_SHADER_PATH, PARTICLE_FRAGMENT_SHADER_PATH);
	circleShader = new Shader(CIRCLE_VERTEX_SHADER_PATH, CIRCLE_FRAGMENT_SHADER_PATH);
	particleTexture = loadTexture("../textures/flame.png");
	GLint stencilBits = 0;
	glGetIntegerv(GL_STENCIL_BITS, &stencilBits);
	if (stencilBits < 3) logger()->warn("Character outlines disabled: insufficient stencil bits");
	ifstream json_model_paths("../model_paths.json");
	json pathObjs = json::parse(json_model_paths);
	for (auto & obj : pathObjs["data"]) {
		if (obj["animated"]) {
			models[(unsigned int)obj["model_id"]] = ModelData{ 
				new Model(obj["path"], obj["texture_path"], true), 
				glm::vec4((float)(obj["color_rgb"][0]), (float)(obj["color_rgb"][1]), (float)(obj["color_rgb"][2]), 1.0f), 
				animationShader, 
				TEXTURE, 
				0 
			};
			auto model = models.at((unsigned int)obj["model_id"]).model;
			if (stencilBits >= 3) model->outlineId = obj["model_id"];
			model->ticksPerSecond = obj["ticks_per_second"];
			for (const auto& clip : obj["animations"]) {
				model->animation_frames.push_back({(float)clip[0] * model->ticksPerSecond / 30.0f,
					(float)clip[1] * model->ticksPerSecond / 30.0f});
			}
			model->BoneTransform(0);
		}
		else if ((unsigned int)obj["model_id"] == 301) {
			models[(unsigned int)obj["model_id"]] = ModelData{ new Model(obj["path"], obj["texture_path"], false), glm::vec4((float)(obj["color_rgb"][0]), (float)(obj["color_rgb"][1]), (float)(obj["color_rgb"][2]), 0.2f), circleShader, COLOR, 0 };
			circle = models[(unsigned int)obj["model_id"]].model;
		}
		// the sphere for king's silence
		else {
			models[(unsigned int)obj["model_id"]] = ModelData{ new Model(obj["path"], obj["texture_path"], false), glm::vec4((float)(obj["color_rgb"][0]), (float)(obj["color_rgb"][1]), (float)(obj["color_rgb"][2]), 1.0f), staticShader, TEXTURE, 0 };
		}
	}

	ifstream json_model_locations("../env_model_locations.json");
	unsigned int envCounter = 4000000000;
	json jsonObjs = json::parse(json_model_locations);
	for (auto & obj : jsonObjs["data"]) {
		Transform * envobj = new Transform(envCounter++, glm::translate(glm::mat4(1.0f), glm::vec3((float)(obj["translate"][0]), (float)(obj["translate"][1]), (float)(obj["translate"][2]))),
			glm::rotate(glm::mat4(1.0f), (float)obj["rotate"] / 180.0f * glm::pi<float>(), glm::vec3(0, 1, 0)),
			glm::scale(glm::mat4(1.0f), glm::vec3((float)obj["scale"], (float)obj["scale"], (float)obj["scale"])));

		envobj->model_ids.insert((int)obj["model_id"]);
		env_objs.push_back(envobj);
	}
	this->game = game;
	this->network = network;
	this->leaderBoard = leaderBoard;
	this->killstreak_data = killstreak_data;

	// Floor
	groundMask = bakeGroundMask(env_objs);
	glGenVertexArrays(1, &groundVAO);
	courtyardShader = new Shader("../shaders/courtyard.vert", "../shaders/courtyard.frag");
	courtyardShader->use();
	courtyardShader->setInt("groundMask", 0);
	courtyardShader->setVec4("hillBounds", HILL_LEFT, HILL_TOP, HILL_RIGHT, HILL_BOTTOM);
}


/*
	Reset scene elements before kill phase.
*/
void ClientScene::resetPreKillPhase()
{
	waitingForRound = true;
	roundPoseReady = false;
	// reset directional skill input
	player.action_state = ACTION_MOVEMENT; 
	player.isPrepProjectile = false;
	moveQueued = false;
	player.isAlive = true;
	player.isSilenced = false;

	// reset all timers
	for (auto & timer : skill_timers) {
		timer = nanoseconds::zero();
	}
	respawn_timer = nanoseconds::zero();
	attackRecovery = nanoseconds::zero();
	skillDurationTimer = nanoseconds::zero();
	evadeDurationTimer = nanoseconds::zero();
	sprintDurationTimer = nanoseconds::zero();
	invincibilityTimer = nanoseconds::zero();
	kingSilenceHemisphereTimer = nanoseconds::zero();
	isCharging = false;

	// interrupt death animation if necessary
	for (auto & model : models) {
		if (model.second.model->isAnimated) {
			auto & modelPtr = model.second.model;
			modelPtr->isPlayingActiveAnimation = false;
			modelPtr->curr_mode = spawn;
			modelPtr->movementMode = idle;
			modelPtr->animationMode = spawn;
			modelPtr->BoneTransform(0);
		}
	}
	// reset evade
	clientSceneGraphMap[player.root_id]->isEvading = false;

	// reset invisibility
	clientSceneGraphMap[player.root_id]->isInvisible = false;

	// reset invincibility
	player.isInvincible = false;
	clientSceneGraphMap[player.root_id]->isInvincible = false;
}


void ClientScene::initialize_skills(ArcheType selected_type) {

	unordered_map<unsigned int, Skill>* skill_map = new unordered_map<unsigned int, Skill>();
	unordered_map<ArcheType, vector<unsigned int>> *archetype_skillset = new unordered_map<ArcheType, vector<unsigned int>>();

	Skill::load_archtype_data(skill_map, archetype_skillset);
	silenceRadius = skill_map->at(KING_SILENCE).range;

	// get list of skills for archetype
	unordered_map<ArcheType, vector<unsigned int>>::iterator a_it = archetype_skillset->find(selected_type);
	vector<unsigned int> vec = a_it->second;

	// push each skill into personal skills
	for (auto skill_id : vec) {
		unordered_map<unsigned int, Skill>::iterator s_it = skill_map->find(skill_id);
		player.availableSkills.push_back(s_it->second);
	}

	skill_timers = vector<nanoseconds>(player.availableSkills.size(), nanoseconds::zero());
	attackRecovery = nanoseconds::zero();
	respawn_timer = nanoseconds::zero();
	skillDurationTimer = nanoseconds::zero();
	evadeDurationTimer = nanoseconds::zero();
	sprintDurationTimer = nanoseconds::zero();
	invincibilityTimer = nanoseconds::zero();
	kingSilenceHemisphereTimer = nanoseconds::zero();
	player.modelType = selected_type;
}

void ClientScene::clean_up()
{
	delete(camera);
	delete(root);
	glDeleteVertexArrays(1, &groundVAO);
	glDeleteTextures(1, &groundMask);
	delete(courtyardShader);
	delete(staticShader);
	delete(animationShader);
	delete(particleShader);
	delete(circleShader);
}

void ClientScene::initialize_UI(GLFWwindow* window) {

	ctx = nk_glfw3_init(window, NK_GLFW3_DEFAULT);
	{const void *image; int w, h;
	struct nk_font_config cfg = nk_font_config(0);
	struct nk_font_atlas *atlas;
	nk_glfw3_font_stash_begin(&atlas);
	media.font_14 = nk_font_atlas_add_from_file(atlas, "../nuklear-master/extra_font/monogram_extended.ttf", 14.0f, &cfg);

	media.font_18 = nk_font_atlas_add_from_file(atlas, "../nuklear-master/extra_font/monogram_extended.ttf", 18.0f, &cfg);

	media.font_20 = nk_font_atlas_add_from_file(atlas, "../nuklear-master/extra_font/monogram_extended.ttf", 20.0f, &cfg);
	media.font_22 = nk_font_atlas_add_from_file(atlas, "../nuklear-master/extra_font/monogram_extended.ttf", 22.0f, &cfg);
	media.font_32 = nk_font_atlas_add_from_file(atlas, "../nuklear-master/extra_font/monogram_extended.ttf", 32.0f, &cfg);
	media.font_48 = nk_font_atlas_add_from_file(atlas, "../nuklear-master/extra_font/monogram_extended.ttf", 48.0f, &cfg);

	media.font_64 = nk_font_atlas_add_from_file(atlas, "../nuklear-master/extra_font/monogram_extended.ttf", 64.0f, &cfg);

	media.font_128 = nk_font_atlas_add_from_file(atlas, "../nuklear-master/extra_font/monogram_extended.ttf", 128.0f, &cfg);
	nk_glfw3_font_stash_end();
	}
	glfw.atlas.default_font = media.font_32;
	nk_style_set_font(ctx, &(media.font_32->handle));
	//create media
	media.mage = icon_load("../icon/mage_icon.png");
	media.assasin = icon_load("../icon/assassin_icon.png");
	media.king = icon_load("../icon/king_icon.png");
	media.warrior = icon_load("../icon/warrior_icon.png");

	media.points = icon_load("../icon/trophy.png");
	media.gold = icon_load("../icon/gold.png");
	media.lobby_background = icon_load("../icon/lobbybg.jpg");
	media.prepare_background = icon_load("../icon/preparebg.jpeg");
	media.mage_skills[2] = icon_load("../icon/new_icon/evade_skill.png");
	media.mage_skills[3] = icon_load("../icon/new_icon/projectile_skill.png");
	media.mage_skills[1] = icon_load("../icon/new_icon/pyro.png");
	media.mage_skills[0] = icon_load("../icon/new_icon/Meteor.png");
	media.mage_silenced[1] = icon_load("../icon/new_icon/pyro_silence.png");
	media.mage_silenced[0] = icon_load("../icon/new_icon/Meteor_silence.png");
	media.warrior_skills[2] = icon_load("../icon/new_icon/evade_skill.png");
	media.warrior_skills[3] = icon_load("../icon/new_icon/projectile_skill.png");
	media.warrior_skills[1] = icon_load("../icon/new_icon/whirlwind_skill.png");
	media.warrior_skills[0] = icon_load("../icon/new_icon/charge_skill.png");
	media.warrior_silenced[1] = icon_load("../icon/new_icon/whirlwind_skill_silence.png");
	media.warrior_silenced[0] = icon_load("../icon/new_icon/charge_skill_silence.png");
	media.assassin_skills[2] = icon_load("../icon/new_icon/evade_skill.png");
	media.assassin_skills[3] = icon_load("../icon/new_icon/projectile_skill.png");
	media.assassin_skills[1] = icon_load("../icon/new_icon/invisibility_skill.png");
	media.assassin_skills[0] = icon_load("../icon/new_icon/sprint_skill.png");
	media.assassin_silenced[1] = icon_load("../icon/new_icon/invisibility_skill_silence.png");
	media.assassin_silenced[0] = icon_load("../icon/new_icon/sprint_skill_silence.png");
	media.king_skills[2] = icon_load("../icon/new_icon/evade_skill.png");
	media.king_skills[3] = icon_load("../icon/new_icon/projectile_skill.png");
	media.king_skills[1] = icon_load("../icon/new_icon/king_cross_skill.png");
	media.king_skills[0] = icon_load("../icon/new_icon/silence_skill.png");
	media.king_silenced[1] = icon_load("../icon/skills/king-aoe.png");
	media.king_silenced[0] = icon_load("../icon/skills/king-silence.png");

	media.left_arrow = icon_load("../icon/arrow_left.png");
	media.right_arrow = icon_load("../icon/arrow_right.png");
	guiStatuses.betAmount = 0;
	guiStatuses.currPrepareLayout = 0;
	guiStatuses.shopCategory = 0;
}

void  ClientScene::text_input(GLFWwindow *win, unsigned int codepoint)
{
	(void)win;
	if (glfw.text_len < NK_GLFW_TEXT_MAX)
		glfw.text[glfw.text_len++] = codepoint;
}


GLFWwindow* ClientScene::create_window()
{
	// Initialize GLFW
	if (!glfwInit())
	{
		fprintf(stderr, "Failed to initialize GLFW\n");
		return NULL;
	}

	const char* driver = std::getenv("GALLIUM_DRIVER");
	const bool software = driver && std::string(driver) == "llvmpipe";
	glfwWindowHint(GLFW_STENCIL_BITS, 8);
	if (!software) glfwWindowHint(GLFW_SAMPLES, 4);
	auto monitor = glfwGetPrimaryMonitor();
	const GLFWvidmode* mode = glfwGetVideoMode(monitor);
	//glfwWindowHint(GLFW_RED_BITS, mode->redBits);
	//glfwWindowHint(GLFW_GREEN_BITS, mode->greenBits);
	//glfwWindowHint(GLFW_BLUE_BITS, mode->blueBits);
	//glfwWindowHint(GLFW_REFRESH_RATE, mode->refreshRate);
	int width = mode->width;
	int height = mode->height;
	// Avoid rendering a full high-DPI desktop on the CPU.
	if (software) {
		if (width > 1280) width = 1280;
		if (height > 900) height = 900;
	}
	GLFWwindow* window = glfwCreateWindow(width, height, window_title, NULL, NULL);


	// Create the GLFW window
	//GLFWwindow* window = glfwCreateWindow(width, height, window_title, glfwGetPrimaryMonitor(), NULL);

	// Check if the window could not be created
	if (!window)
	{
		fprintf(stderr, "Failed to open GLFW window.\n");
		fprintf(stderr, "Either GLFW is not installed or your graphics card does not support modern OpenGL.\n");
		glfwTerminate();
		return NULL;
	}

	// Make the context of the window
	glfwMakeContextCurrent(window);

	// Set swap interval to 1
	glfwSwapInterval(1);

	// Get the width and height of the framebuffer to properly resize the window
	glfwGetFramebufferSize(window, &width, &height);
	// Call the resize callback to make sure things get drawn immediately
	//ClientScene::resize_callback(window, width, height);
	ClientScene::width = width;
	ClientScene::height = height;
	// Set the viewport size. This is the only matrix that OpenGL maintains for us in modern OpenGL!
	glViewport(0, 0, width, height);
	return window;
}

// The launcher owns the server separately from the local player. Only the
// pre-game handshake is cancellable; a running server receives a stop signal.
class MenuSession {
	const char* executable;
	const string program;
	const string signal = "Local\\KillstreakMenu-" + to_string(GetCurrentProcessId());
	HANDLE ready = CreateEventA(nullptr, FALSE, FALSE, signal.c_str());
	HANDLE stop = CreateEventA(nullptr, TRUE, FALSE, (signal + "-stop").c_str());
	HANDLE server = nullptr;
	HANDLE player = nullptr;

	HANDLE launch(const char* mode, const char* address) {
		ResetEvent(ready);
		const auto child = _spawnl(_P_NOWAIT, executable, program.c_str(), mode, address, signal.c_str(), nullptr);
		if (child != -1) return reinterpret_cast<HANDLE>(child);
		perror("Cannot launch multiplayer");
		return nullptr;
	}

	static int finish(HANDLE& child) {
		DWORD code;
		const int result = GetExitCodeProcess(child, &code) ? int(code) : EXIT_FAILURE;
		CloseHandle(child);
		child = nullptr;
		return result;
	}

	void stopServer() {
		if (!server) return;
		SetEvent(stop);
		WaitForSingleObject(server, INFINITE);
		finish(server);
	}

public:
	explicit MenuSession(const char* path) : executable(path), program(string("\"") + path + "\"") {}
	~MenuSession() {
		stopServer();
		if (ready) CloseHandle(ready);
		if (stop) CloseHandle(stop);
	}

	void start(StartMenu& menu) {
		menu.mode = nullptr;
		menu.cancel = false;
		if (ready && stop) {
			if (menu.page == StartMenu::Host) {
				ResetEvent(stop);
				server = launch("server", menu.address());
			} else player = launch("join", menu.address());
		}
		menu.connecting = menu.page == StartMenu::Host ? server != nullptr : player != nullptr;
		if (!menu.connecting) menu.launchFailed(EXIT_FAILURE);
	}

	void poll(StartMenu& menu, GLFWwindow* window) {
		if (menu.endSession) {
			stopServer();
			menu.endSession = false;
			menu.quit = menu.quitAfterEnd;
			menu.open(StartMenu::Home);
		}
		if (server && WaitForSingleObject(server, 0) == WAIT_OBJECT_0) {
			const int status = finish(server);
			if (menu.connecting && menu.page == StartMenu::Host && !player) {
				menu.connecting = false;
				menu.launchFailed(status);
			}
		}
		if (menu.hostingSession && !server &&
			(menu.page == StartMenu::EndSession || (menu.page == StartMenu::Home && menu.selected == 6)))
			menu.open(StartMenu::Home);
		menu.hostingSession = server != nullptr;
		if (!menu.connecting) return;
		if (menu.cancel) {
			if (player) {
				// This handle is only the connector spawned by this menu, never the server.
				if (WaitForSingleObject(player, 0) == WAIT_TIMEOUT && !TerminateProcess(player, ERROR_CANCELLED)) {
					logger()->error("Could not cancel the connection: {}", GetLastError());
					menu.cancel = false;
					return;
				}
				WaitForSingleObject(player, INFINITE);
				finish(player);
			}
			if (menu.page == StartMenu::Host) stopServer();
			menu.connecting = false;
			menu.open(menu.page);
			return;
		}
		if (WaitForSingleObject(ready, 0) == WAIT_OBJECT_0) {
			if (!player) {
				player = launch("join", menu.address());
				if (!player) {
					stopServer();
					menu.connecting = false;
					menu.launchFailed(EXIT_FAILURE);
				}
				return;
			}
			menu.connecting = false;
			glfwHideWindow(window);
			while (WaitForSingleObject(player, 50) == WAIT_TIMEOUT) glfwPollEvents();
			glfwShowWindow(window);
		}
		if (player && WaitForSingleObject(player, 0) == WAIT_OBJECT_0) {
			const int status = finish(player);
			if (menu.connecting && menu.page == StartMenu::Host) stopServer();
			menu.connecting = false;
			if (status == EXIT_SUCCESS) menu.open(StartMenu::Home);
			else if (status == 45) menu.open(StartMenu::Join);
			else menu.launchFailed(status);
		}
	}
};

int ClientScene::runStartMenu(const char* executable) {
	auto* menuWindow = create_window();
	if (!menuWindow) return EXIT_FAILURE;
	setup_opengl_settings();
	initialize_UI(menuWindow);
	_putenv_s("KILLSTREAK_LAUNCHER", "menu");
	const string program = string("\"") + executable + "\"";
	StartMenu menu;
	MenuSession session(executable);
	glfwSetWindowUserPointer(menuWindow, &menu);
	glfwSetCharCallback(menuWindow, Window_static::text_callback);
	glfwSetKeyCallback(menuWindow, [](GLFWwindow* win, int key, int, int action, int) {
		if (action == GLFW_PRESS) static_cast<StartMenu*>(glfwGetWindowUserPointer(win))->key(key);
	});
	while (!menu.quit) {
		glfwPollEvents();
		if (glfwWindowShouldClose(menuWindow)) {
			glfwSetWindowShouldClose(menuWindow, false);
			if (menu.connecting) menu.cancel = true;
			else menu.requestQuit();
		}
		session.poll(menu, menuWindow);
		if (menu.quit) break;
		glfwGetWindowSize(menuWindow, &width, &height);
		if (width <= 0 || height <= 0) {
			Sleep(50);
			continue;
		}
		glViewport(0, 0, width, height);
		glClear(GL_COLOR_BUFFER_BIT);
		nk_glfw3_new_frame();
		menu.draw(ctx, &media, width, height);
		nk_glfw3_render(NK_ANTI_ALIASING_OFF, MAX_VERTEX_BUFFER, MAX_ELEMENT_BUFFER);
		glfwSwapBuffers(menuWindow);
		if (!menu.mode || menu.quit || glfwWindowShouldClose(menuWindow)) continue;
		if (menu.addressPage()) {
			session.start(menu);
			continue;
		}

		// Keep each match's sockets, player state and OpenGL resources in its own process.
		glfwHideWindow(menuWindow);
		string replay;
		int result;
		do {
			const char* argument = replay.empty() ? nullptr : replay.c_str();
			const auto child = _spawnl(_P_NOWAIT, executable, program.c_str(), menu.mode, argument, nullptr);
			if (child == -1) {
				perror("Cannot start match");
				result = EXIT_FAILURE;
				break;
			}
			const auto process = reinterpret_cast<HANDLE>(child);
			while (WaitForSingleObject(process, 50) == WAIT_TIMEOUT) glfwPollEvents();
			DWORD code;
			result = GetExitCodeProcess(process, &code) ? int(code) : EXIT_FAILURE;
			CloseHandle(process);
			if (result >= 40 && result <= 44) replay = result == 40 ? "" : to_string(result-40);
		} while (result >= 40 && result <= 44);
		if (result == 0) menu.open(StartMenu::Home, menu.selected);
		else menu.launchFailed(result);
		glfwShowWindow(menuWindow);
	}
	nk_glfw3_shutdown();
	glfwDestroyWindow(menuWindow);
	glfwTerminate();
	return EXIT_SUCCESS;
}

void ClientScene::updateTimers(nanoseconds timePassed) {
	while (!guiStatuses.killUpdates.empty() && guiStatuses.killUpdates.back().expires <= glfwGetTime())
		guiStatuses.killUpdates.pop_back();
	//update kill streak timers
	auto streakIter = guiStatuses.killStreakUpdates.begin();
	for (; streakIter != guiStatuses.killStreakUpdates.end();) {
		auto & ns = (*streakIter).second;
		ns -= timePassed;
		if (ns < nanoseconds::zero()) {
			streakIter = guiStatuses.killStreakUpdates.erase(streakIter);
		}
		else {
			++streakIter;
		}
	}

	// update individual skill timers
	for (int i = 0; i < skill_timers.size(); i++) {
		if (skill_timers[i] > nanoseconds::zero()) {
			skill_timers[i] -= timePassed;
			if (skill_timers[i] < nanoseconds::zero()) {
				skill_timers[i] = nanoseconds::zero();
				audio.play(glm::vec3(0), COOLDOWN_RESET_AUDIO);
				//logger()->debug("skill {} is ready to fire!", i);
			}
		}
	}
	if (attackRecovery > nanoseconds::zero()) attackRecovery -= timePassed;

	// update respawn timer
	if (respawn_timer > nanoseconds::zero())
	{
		respawn_timer -= timePassed;
		if (respawn_timer <= nanoseconds::zero()) {		
			// send respawn packet to server
			ClientInputPacket respawnPacket = game->createRespawnPacket();
			network->sendToServer(respawnPacket);
			respawn_timer = nanoseconds::zero();
		}
	}

	// update skill duration
	if (skillDurationTimer > nanoseconds::zero()) {
		skillDurationTimer -= timePassed;
		if (skillDurationTimer <= nanoseconds::zero()) {
			// hardcode for assassin and king (only classes w duration skills)
			if (player.modelType == ASSASSIN) {
				ClientInputPacket cancelInvisibilityPacket = game->createSkillPacket(NULL_POINT, VISIBILITY);
				network->sendToServer(cancelInvisibilityPacket);
				skillDurationTimer = nanoseconds::zero();
				logger()->debug("INVISIBILITY OVER SENDING TO SERVER!");
			}
			if (player.modelType == KING) {
				logger()->debug("sent unsilence packet");
				ClientInputPacket unsilencePacket = game->createSkillPacket(NULL_POINT, 34);
				network->sendToServer(unsilencePacket);
			}
			skillDurationTimer = nanoseconds::zero();
		}
	}

	// update evade duration
	if (evadeDurationTimer > nanoseconds::zero()) {
		evadeDurationTimer -= timePassed;
		if (evadeDurationTimer <= nanoseconds::zero()) {
			ClientInputPacket unevadePacket = game->createSkillPacket(NULL_POINT, UNEVADE);
			network->sendToServer(unevadePacket);
			evadeDurationTimer = nanoseconds::zero();
		}
	}

	// update sprint duration
	if (sprintDurationTimer > nanoseconds::zero()) {
		sprintDurationTimer -= timePassed;
		if (sprintDurationTimer <= nanoseconds::zero()) {
			ClientInputPacket unsprintPacket = game->createSkillPacket(NULL_POINT, UNSPRINT);
			network->sendToServer(unsprintPacket);
			sprintDurationTimer = nanoseconds::zero();
		}
	}

	// update invincibility duration
	if (invincibilityTimer > nanoseconds::zero()) {
		invincibilityTimer -= timePassed;
		if (invincibilityTimer <= nanoseconds::zero()) {
			ClientInputPacket vulnerablePacket = game->createSkillPacket(NULL_POINT, VULNERABLE);
			network->sendToServer(vulnerablePacket);
			invincibilityTimer = nanoseconds::zero();
		}
	}

	// update king silence hemisphere duration
	if (kingSilenceHemisphereTimer > nanoseconds::zero()) {
		kingSilenceHemisphereTimer -= timePassed;
		if (kingSilenceHemisphereTimer <= nanoseconds::zero()) {
			ClientInputPacket disappearHemispherePacket = game->createSkillPacket(NULL_POINT, END_SILENCE_HEMISPHERE);
			network->sendToServer(disappearHemispherePacket);
			kingSilenceHemisphereTimer = nanoseconds::zero();
		}
	}
}

void ClientScene::renderSkillInfo(GLFWwindow* window, int seconds) {
	glfwPollEvents();
	nk_glfw3_new_frame();
	skill_info_page(ctx, &media, width, height, game, seconds);


	nk_glfw3_render(NK_ANTI_ALIASING_OFF, MAX_VERTEX_BUFFER, MAX_ELEMENT_BUFFER);

	// Swap buffers
	glfwSwapBuffers(window);
}

void ClientScene::resize_callback(GLFWwindow* window, int width, int height)
{
	ClientScene::width = width;
	ClientScene::height = height;
	// Set the viewport size. This is the only matrix that OpenGL maintains for us in modern OpenGL!
	glViewport(0, 0, width, height);

	if (height > 0)
	{
		camera->SetAspect((float)width / (float)height);
	}
	if (width < 600) {
		glfw.atlas.default_font = media.font_14;
		nk_style_set_font(ctx, &(media.font_14->handle));
	} else if(width < 900) {
		glfw.atlas.default_font = media.font_18;
		nk_style_set_font(ctx, &(media.font_18->handle));
	}
	else if (width < 1200) {
		glfw.atlas.default_font = media.font_22;
		nk_style_set_font(ctx, &(media.font_22->handle));
	}
	else {
		glfw.atlas.default_font = media.font_32;
		nk_style_set_font(ctx, &(media.font_32->handle));

	}
}

void ClientScene::idle_callback()
{
	const double now = glfwGetTime();
	const float elapsed = static_cast<float>(now - lastAnimationFrame);
	lastAnimationFrame = now;
	if (waitingForRound || game->currPhase != KILL) return;
	camera->Update(elapsed);
	for (auto &model : models) {
		if (model.second.model->isAnimated) {
			model.second.model->BoneTransform(elapsed);
		}
	}

	for (auto &node : clientSceneGraphMap) {
		node.second->clientUpdate();
	}
	const auto localModel = models.at(player.modelType).model;
	roundPoseReady = roundPoseReady || localModel->curr_mode != spawn ||
		localModel->animationTime > localModel->animation_frames[spawn][0];
	if (moveQueued && game->currPhase == KILL && player.isAlive && !movementLocked())
		requestMove(queuedDestination);
}

void ClientScene::renderPreparePhase(GLFWwindow* window) {


	/* Input */
	glfwPollEvents();
	nk_glfw3_new_frame();
	const int before = player.gold;
	prepare_layout(ctx, &media, ClientScene::width, ClientScene::height, &this->player, leaderBoard,usernames, archetypes,game, guiStatuses);
	if (!isLocalMatch() && game->currPhase == PREPARE && player.gold != before)
		game->sendShop(false);


	nk_glfw3_render(NK_ANTI_ALIASING_OFF, MAX_VERTEX_BUFFER, MAX_ELEMENT_BUFFER);

	// Swap buffers
	glfwSwapBuffers(window);
}

void ClientScene::renderFinalPhase(GLFWwindow* window) {
	/* Input */
	glfwPollEvents();
	nk_glfw3_new_frame();
	winner_layout(ctx, &media, ClientScene::width, ClientScene::height, leaderBoard, usernames, archetypes, game);


	nk_glfw3_render(NK_ANTI_ALIASING_OFF, MAX_VERTEX_BUFFER, MAX_ELEMENT_BUFFER);

	// Swap buffers
	glfwSwapBuffers(window);
}
 
 void ClientScene::renderSummaryPhase(GLFWwindow* window) {
	 /* Input */
	glfwPollEvents();
	nk_glfw3_new_frame();
	summary_layout(ctx, &media, ClientScene::width, ClientScene::height, leaderBoard, usernames, archetypes, game);
	if (isLocalMatch() && std::getenv("KILLSTREAK_LAUNCHER")) {
		set_style(ctx, THEME_RED);
		nk_style_set_font(ctx, &media.font_22->handle);
		if (nk_begin(ctx, "Play again", nk_rect(width/2-220, height-80, 440, 68), NK_WINDOW_NO_SCROLLBAR)) {
			nk_layout_row_dynamic(ctx, 48, spectating() ? 1 : 2);
			// The launcher starts a fresh process after this match releases its sockets.
			if (nk_button_label(ctx, "Rematch")) game->exitCode = 40 + game->lobbyClass;
			if (!spectating() && nk_button_label(ctx, "Change class")) game->exitCode = 40;
			if (game->exitCode) glfwSetWindowShouldClose(window, true);
		}
		nk_end(ctx);
		nk_style_set_font(ctx, &glfw.atlas.default_font->handle);
	}


	nk_glfw3_render(NK_ANTI_ALIASING_OFF, MAX_VERTEX_BUFFER, MAX_ELEMENT_BUFFER);

	// Swap buffers
	glfwSwapBuffers(window);
 }


void ClientScene::renderLobbyPhase(GLFWwindow* window) {
	
	
	 /* Input */
	glfwPollEvents();
	nk_glfw3_new_frame();
	lobby_layout(ctx, &media, ClientScene::width, ClientScene::height, game);

	nk_glfw3_render(NK_ANTI_ALIASING_OFF, MAX_VERTEX_BUFFER, MAX_ELEMENT_BUFFER);

	// Swap buffers
	glfwSwapBuffers(window);
}

void ClientScene::renderKillPhase(GLFWwindow* window) {
	glfwPollEvents();
	if (steering && glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) != GLFW_PRESS) steering = false;
	if (steering && glfwGetTime() >= steerAt) {
		double x,y;
		glfwGetCursorPos(window, &x, &y);
		const glm::vec2 cursor(x,y);
		if (glm::distance(cursor, steerCursor) >= 6.0f) {
			requestMove(viewToWorldCoordTransform(x,y));
			steerCursor = cursor;
		}
		steerAt = glfwGetTime() + 0.065;
	}
	const auto& vpMatrix = camera->GetViewProjectMtx();
	const double now = glfwGetTime();
	const bool tracking = !spectating() && roundPoseReady && player.isAlive;
	const Point focus = tracking ? Point(clientSceneGraphMap.at(player.root_id)->M[3]) : camera->cam_look_at;
	animationShader->use();
	animationShader->setVec3("cameraPosition", camera->cam_pos);
	animationShader->setVec2("pixelStep", 2.0f / width, 2.0f / height);
	staticShader->use();
	staticShader->setVec3("cameraPosition", camera->cam_pos);
	staticShader->setFloat("ambientTime", float(now));
	staticShader->setVec3("focusPosition", focus + Point(0, 3, 0));
	staticShader->setBool("trackPlayer", tracking);

	// environment objects
	for (auto &env_obj : env_objs) {
		env_obj->draw(models, glm::mat4(1.0f), vpMatrix, clientSceneGraphMap);
	}

	courtyardShader->use();
	courtyardShader->setFloat("ambientTime", float(now));
	courtyardShader->setVec2("focus", focus.x, focus.z);
	courtyardShader->setVec3("impact", meteorCenter.x, meteorCenter.z,
		glm::clamp(float((impactUntil-now) / 0.24), 0.0f, 1.0f));
	const float wave = glm::clamp(float((now-silenceCastAt)/0.50), 0.f, 1.f);
	courtyardShader->setVec4("silenceWave", silenceOrigin.x, silenceOrigin.z,
		silenceRadius * (1 - (1-wave)*(1-wave)), 1 - glm::smoothstep(.52f,1.f,wave));
	courtyardShader->setBool("hill", !isPractice() && (round_number == 3 || round_number == 4));
	courtyardShader->setInt("controlled", spectating() ? -1 : game->client_id);
	for (int id = 0; id < ARENA_SIZE; ++id) {
		const auto actor = arenaPlayers[id];
		const bool visible = roundPoseReady && actor && actor->enabled && !arenaDead[id];
		const Point pos = visible ? Point(actor->M[3]) : Point(-1000);
		courtyardShader->setVec2("feet[" + to_string(id) + "]", pos.x, pos.z);
		const float energy = visible && castSkill[id] != KING_SILENCE ?
			glm::clamp(1.0f - float(now-castTime[id]) / 0.26f, 0.f, 1.f) : 0.f;
		const Point light = energy > 0 ? classLight(archetypes[id]) : Point(0);
		courtyardShader->setVec4("spellLight[" + to_string(id) + "]", glm::vec4(light, energy));
	}
	courtyardShader->setMat4("viewProjection", vpMatrix);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, groundMask);
	glBindVertexArray(groundVAO);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	// Depth-test the motes against scenery without obscuring fighters or shots.
	courtyardShader->setBool("motes", true);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE);
	glDepthMask(GL_FALSE);
	glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, 40);
	glDepthMask(GL_TRUE);
	glDisable(GL_BLEND);
	courtyardShader->setBool("motes", false);
	glBindVertexArray(0);

	// players
	if (roundPoseReady) root->draw(models, glm::mat4(1.0f), vpMatrix, clientSceneGraphMap);

	const bool aiming = player.action_state == ACTION_DIRECTIONAL_SKILL;
	const bool aimingMeteor = aiming && player.modelType == MAGE && !player.isPrepProjectile;
	const Point aimMarker = aiming ? aimDestination(window) : Point(0);

	nk_glfw3_new_frame();

	if (roundPoseReady) {
		nk_style_push_style_item(ctx, &ctx->style.window.fixed_background, nk_style_item_color(nk_rgba(0,0,0,0)));
		if (nk_begin(ctx, "Markers", nk_rect(0, 0, width, height), NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_NO_INPUT | NK_WINDOW_BACKGROUND)) {
			auto canvas = nk_window_get_canvas(ctx);
			const CombatEffects fx{canvas, vpMatrix, width, height};
			auto project = [&](Point world) { return fx.project(world); };
			if (!spectating() && player.isAlive) fx.playerRing(Point(clientSceneGraphMap.at(player.root_id)->M[3]));
			fx.movement(feedback.goal, float(moveMarkerUntil-now));
			fx.hit(hitPoint, float(hitUntil-now));
			fx.impact(meteorCenter, float(impactUntil-now));
			if (wave < 1) fx.silence(silenceOrigin, wave);
			for (int id = 0; id < GAME_SIZE; ++id) {
				const auto actor = arenaPlayers[id];
				if (!actor || arenaDead[id] || !actor->enabled) continue;
				if (actor->isSilenced && actor != practiceTarget && (!isArena() || (!spectating() && id == game->client_id))) {
					const auto head = project(Point(actor->M[3]) + Point(0,9,0));
					silenceSeal(canvas, head.x, head.y-16);
				}
				fx.cast(archetypes[id], castSkill[id], castOrigin[id], Point(actor->M[3]), float(now-castTime[id]));
			}
			if (aimingMeteor || meteorIncoming) {
				const auto center = aimingMeteor ? aimMarker : meteorCenter;
				const auto screen = project(center);
				if (screen.x > -width && screen.x < 2*width && screen.y > -height && screen.y < 2*height) {
					constexpr int segments = 48;
					float ring[(segments + 1) * 2];
					for (int i = 0; i <= segments; ++i) {
						const float angle = glm::two_pi<float>() * i / segments;
						const auto edge = project(center + METEOR_RADIUS * Point(cos(angle), 0, sin(angle)));
						ring[i*2] = edge.x;
						ring[i*2+1] = edge.y;
					}
					const auto color = !spectating() && player.modelType == MAGE ? highlightColor : nk_rgb(255, 111, 70);
					nk_stroke_polyline(canvas, ring, segments+1, 4, panelColor);
					nk_stroke_polyline(canvas, ring, segments+1, 2, color);
				}
			}
			if (isArena()) {
				// Keep nameplates off the raised stone caps, even at spectator zoom.
				vector<struct nk_rect> occupied;
				for (const auto* object : env_objs) {
					if (!object->model_ids.count(107)) continue;
					const auto center = Point(object->M[3]);
					const auto back = project(center + Point(0, 3.65f, -1.75f));
					const auto front = project(center + Point(0, 3.35f, 1.75f));
					const float halfWidth = project(center + Point(1.75f, 3.35f, 1.75f)).x - front.x;
					occupied.push_back(nk_rect(std::min(back.x, front.x) - halfWidth, back.y,
						std::abs(front.x - back.x) + 2 * halfWidth, front.y - back.y));
				}
				for (int id = 0; id < ARENA_SIZE; ++id) {
					const auto actor = arenaPlayers[id];
					if (!actor || arenaDead[id] || !actor->enabled) continue;
					const bool ownPlayer = !spectating() && id == game->client_id;
					if (ownPlayer) continue;
					if (!spectating() && player.isAlive) {
						fx.warning(Point(actor->M[3]), arenaAttack[id], archetypes[id],
							Point(arenaPlayers[game->client_id]->M[3]));
					}
					const auto pos = project(Point(actor->M[3]));
					if (pos.x < 0 || pos.x > width || pos.y < 0 || pos.y > height) continue;
					const auto font = &media.font_22->handle;
					const auto& label = usernames[id];
					const bool warning = arenaAttack[id].slot >= 0 && !(arenaAttack[id].slot == 3 && archetypes[id] == MAGE);
					const float len = font->width(font->userdata, font->height, label.c_str(), label.size());
					const auto head = project(Point(actor->M[3]) + Point(0, 9, 0));
					const float badge = actor->isSilenced ? 28.f : 0.f;
					const float tagWidth = len+16+badge;
					auto tag = nk_rect(glm::clamp(pos.x-tagWidth/2, 0.0f, std::max(0.0f,width-tagWidth)),
						head.y-32, tagWidth, 28);
					for (size_t pass = 0; pass < occupied.size(); ++pass) {
						const auto y = tag.y;
						for (const auto& other : occupied) {
							if (tag.x < other.x+other.w && tag.x+tag.w > other.x &&
								tag.y < other.y+other.h+2 && tag.y+tag.h+2 > other.y && other.y >= tag.h+2)
								tag.y = other.y - tag.h - 2;
						}
						if (tag.y == y) break;
					}
					if (tag.y < 0) continue;
					occupied.push_back(tag);
					nk_fill_rect(canvas, tag, 2, actor->isSilenced ? silenceInk : panelColor);
					if (actor->isSilenced) silenceSeal(canvas, tag.x+14, tag.y+14);
					if (warning) nk_fill_rect(canvas, nk_rect(tag.x,tag.y+tag.h-3,tag.w,3), 0, nk_rgb(255,111,70));
					nk_draw_text(canvas, nk_rect(tag.x+8+badge,tag.y+2,len+2,23), label.c_str(), label.size(),
						font, actor->isSilenced ? silenceInk : panelColor, textColor);
				}
			}
			if (practiceTarget) {
				const auto pos = project(Point(practiceTarget->M[3]));
				if (practiceShot.warning) {
					const auto end = project(practiceShot.destination);
					nk_stroke_line(canvas, pos.x, pos.y, end.x, end.y, 8, panelColor);
					nk_stroke_line(canvas, pos.x, pos.y, end.x, end.y, 4, highlightColor);
				}
				const auto tag = nk_rect(pos.x-60, pos.y-132, 120, 36);
				const bool locked = practiceTarget->isSilenced && !targetDown;
				const auto background = locked ? silenceInk : panelColor;
				nk_fill_rect(canvas, tag, 4, background);
				if (locked) silenceSeal(canvas, tag.x+16, tag.y+18);
				const char* label = targetDown ? "Hit!" : practiceShot.warning ? "Dodge!" : "Target";
				const auto font = &media.font_22->handle;
				const float len = font->width(font->userdata, font->height, label, strlen(label));
				nk_draw_text(canvas, nk_rect(pos.x-len/2+(locked ? 14 : 0), tag.y+6, len+2, 24),
					label, strlen(label), font, background, locked ? silenceColor : highlightColor);
			}
			if (aiming && !aimingMeteor) {
				auto& skill = player.availableSkills[player.isPrepProjectile ? PROJ_INDEX : DIR_SKILL_INDEX];
				const auto adjusted = Skill::calculateSkillBasedOnLevel(skill, skill.level);
				fx.aim(clientSceneGraphMap.at(player.root_id)->destination, aimMarker, adjusted.range, !player.isPrepProjectile);
			}
		}
		nk_end(ctx);
		nk_style_pop_style_item(ctx);
	}

	guiStatuses.respawnSeconds = remainingSeconds(respawn_timer);
	kill_layout(ctx, &media, width, height, &player, skill_timers, leaderBoard, usernames, archetypes, game, guiStatuses);

	/* ----------------------------------------- */


	nk_glfw3_render(NK_ANTI_ALIASING_ON, MAX_VERTEX_BUFFER, MAX_ELEMENT_BUFFER);


	// Swap buffers
	glfwSwapBuffers(window);
}

void ClientScene::display_callback(GLFWwindow* window)
{
	glfwGetWindowSize(window, &width, &height);
	if (width <= 0 || height <= 0) {
		glfwPollEvents();
		return;
	}
	glViewport(0, 0, width, height);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

	if (game->currPhase == LOBBY || game->currPhase == LOST ||
		game->currPhase == ROUND_WAIT || game->currPhase == SHOP_WAIT) renderLobbyPhase(window);
	else if (game->currPhase == ClientStatus::KILL) renderKillPhase(window);
	else if (game->currPhase == ClientStatus::PREPARE) renderPreparePhase(window);
	else if (game->currPhase == ClientStatus::FINAL) renderFinalPhase(window);
	else renderSummaryPhase(window);
}

void ClientScene::key_callback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
	if (spectating()) {
		if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) glfwSetWindowShouldClose(window, true);
		return;
	}
	const bool arrowKey = key == GLFW_KEY_LEFT || key == GLFW_KEY_RIGHT || key == GLFW_KEY_UP || key == GLFW_KEY_DOWN;
	if (action != GLFW_PRESS && !(arrowKey && action == GLFW_REPEAT)) return;
	if (game->currPhase == LOST && game->canRejoin && key == GLFW_KEY_ENTER) {
		game->exitCode = 45;
		glfwSetWindowShouldClose(window, true);
		return;
	}
	if (game->currPhase == LOBBY) {
		if (game->inRoom()) {
			if (key == GLFW_KEY_ESCAPE) game->lobbyAction(UNREADY);
			if (key == GLFW_KEY_SPACE) game->lobbyAction(START_GAME_INFO);
			if (key == GLFW_KEY_L) glfwSetWindowShouldClose(window, true);
			return;
		}
		if (game->pending) return;
		if (game->previewing) {
			if (key == GLFW_KEY_ESCAPE) game->previewing = false;
			if (key == GLFW_KEY_SPACE) game->confirmClass = true;
			return;
		}
		if (key == GLFW_KEY_ESCAPE && !game->editingName) glfwSetWindowShouldClose(window, true);
		if (key == GLFW_KEY_TAB) game->toggleNameFocus = true;
		if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) game->confirmClass = true;
		if (!game->editingName && (key == GLFW_KEY_LEFT || key == GLFW_KEY_RIGHT)) {
			game->stepClass(key == GLFW_KEY_RIGHT ? 1 : -1);
		}
		return;
	}
	if ((game->currPhase == SUMMARY || game->currPhase == LOST) && key == GLFW_KEY_ESCAPE) {
		glfwSetWindowShouldClose(window, true);
		return;
	}
	if (game->currPhase == PREPARE) {
		if (key == GLFW_KEY_TAB) guiStatuses.currPrepareLayout = 1 - guiStatuses.currPrepareLayout;
		if (key == GLFW_KEY_SPACE) game->prepareTimer = nanoseconds::zero();
		return;
	}
	if (game->currPhase != KILL) return;
	if (key == GLFW_KEY_SPACE && isPractice() && leaderBoard->currentKills[player.player_id] >= PRACTICE_GOAL) {
		game->prepareTimer = nanoseconds::zero();
		return;
	}
	if (key == GLFW_KEY_F1) {
		game->showControls = !game->showControls;
		return;
	}
	if (key == GLFW_KEY_ESCAPE) {
		game->showControls = false;
		player.action_state = ACTION_MOVEMENT;
		player.isPrepProjectile = false;
		return;
	}
	if (!player.isAlive) return;
	if (key == GLFW_KEY_S) {
		steering = false;
		moveQueued = false;
		moveMarkerUntil = 0;
		player.action_state = ACTION_MOVEMENT;
		player.isPrepProjectile = false;
		network->sendToServer(game->createClientInputPacket(STOP_MOVING, NULL_POINT, -1));
		return;
	}
	if (arrowKey || key == GLFW_KEY_Q || key == GLFW_KEY_R) steering = false;
	if (arrowKey) {
		const Point step((key == GLFW_KEY_RIGHT) - (key == GLFW_KEY_LEFT), 0,
			(key == GLFW_KEY_DOWN) - (key == GLFW_KEY_UP));
		if (player.action_state == ACTION_DIRECTIONAL_SKILL) {
			aimOffset = keyboardAim ? aimOffset + step * 2.0f : step * 14.0f;
			keyboardAim = true;
		} else {
			const Point origin(clientSceneGraphMap.at(player.root_id)->M[3]);
			requestMove(origin + step * 4.0f);
		}
		return;
	}
	if (movementLocked()) return;
	if (player.isSilenced && (key == GLFW_KEY_Q || key == GLFW_KEY_W)) return;
	if (attackRecovery > nanoseconds::zero() && key != GLFW_KEY_E) return;
	if ((key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) && player.action_state == ACTION_DIRECTIONAL_SKILL) {
		castAimedSkill(aimDestination(window));
		return;
	}

	// Check for a key press
	if (action == GLFW_PRESS)
	{
		/*
			Q --> Directional Skill (with the exception of King)
			W --> Omni Directional Skill
			E --> Evade (omni)
			R --> Projectile (directional)
		    
			*******    In meta_data.json    ******
			Skills MUST be in the order of: evade (0), projectile (1), omni (2), directional (3)
		*/
		if (key == GLFW_KEY_Q) // DIRECTIONAL SKILL		
		{

			// check cooldown
			if (skill_timers[DIR_SKILL_INDEX] > nanoseconds::zero()) {
				return;
			}

			// EXCEPTIONS: KING AND ASSASSIN
			if (player.modelType == KING || player.modelType == ASSASSIN) {
				Skill skill = player.availableSkills[DIR_SKILL_INDEX];
				Skill adjustedSkill = Skill::
					calculateSkillBasedOnLevel(skill, skill.level);

				// set cooldown
				if (!player.isSilenced) {
					logger()->debug("q key cooldown set");
					std::chrono::milliseconds ms(adjustedSkill.cooldown);
					skill_timers[DIR_SKILL_INDEX] = nanoseconds(ms);
				}

				std::chrono::milliseconds ms(adjustedSkill.duration);
				// set duration for silence / sprint
				if (player.modelType == KING) {
					skillDurationTimer = nanoseconds(ms);
					kingSilenceHemisphereTimer = nanoseconds(std::chrono::milliseconds(1500));
				}
				else {
					sprintDurationTimer = nanoseconds(ms);
				}

				ClientInputPacket skillPacket = game->createSkillPacket(NULL_POINT, adjustedSkill.skill_id);
				network->sendToServer(skillPacket);
				return;
			}

			// prep for left mouse click
			keyboardAim = false;
			player.action_state = ACTION_DIRECTIONAL_SKILL;
			player.isPrepProjectile = false;
		}
		else if (key == GLFW_KEY_R) { // PROJECTILE SKILL
			// check cooldown
			if (skill_timers[PROJ_INDEX] > nanoseconds::zero()) {
				return;
			}
			// prep for left mouse click
			keyboardAim = false;
			player.action_state = ACTION_DIRECTIONAL_SKILL;
			player.isPrepProjectile = true;
		}
		else if (key == GLFW_KEY_W) { // OMNIDIRECTIONAL SKILL
			// check cooldown
			if (skill_timers[OMNI_SKILL_INDEX] > nanoseconds::zero()) {
				return;
			}
			// cancel prep mode if necessary
			player.action_state = ACTION_MOVEMENT;

			// get skill and adjust
			Skill omniSkill = player.availableSkills[OMNI_SKILL_INDEX];
			Skill adjustedSkill = Skill::calculateSkillBasedOnLevel(omniSkill, omniSkill.level);
			
			// set cooldown
			if (!player.isSilenced) {
				logger()->debug("w key cooldown set");
				std::chrono::milliseconds ms(adjustedSkill.cooldown);
				skill_timers[OMNI_SKILL_INDEX] = nanoseconds(ms);
			}

			// hardcoded case for assassin
			if (player.modelType == ASSASSIN && !player.isSilenced) {
				// play localized sound
				audio.play(glm::vec3(0), ASSASSIN_STEALTH_AUDIO);

				// set duration for invisibility
				std::chrono::milliseconds ms((int)adjustedSkill.duration);
				skillDurationTimer = nanoseconds(ms);
			}
			
			// send server skill packet
			ClientInputPacket omniSkillPacket = game->createSkillPacket(NULL_POINT, adjustedSkill.skill_id);
			network->sendToServer(omniSkillPacket);
		}
		else if (key == GLFW_KEY_E) { // EVADE SKILL
			if (skill_timers[EVADE_INDEX] > nanoseconds::zero()) {
				return;
			}
			// cancel prep mode if necessary
			player.action_state = ACTION_MOVEMENT;

			// get skill and adjust
			Skill evadeSkill = player.availableSkills[EVADE_INDEX];
			Skill adjustedSkill = Skill::calculateSkillBasedOnLevel(evadeSkill, evadeSkill.level);

			// set cooldown
			std::chrono::milliseconds ms(adjustedSkill.cooldown);
			skill_timers[EVADE_INDEX] = nanoseconds(ms);

			// set duration timer
			evadeDurationTimer = nanoseconds(std::chrono::milliseconds(adjustedSkill.duration));

			// play sound
			audio.play(glm::vec3(0), SKELETON_EVADE_2_AUDIO);

			// send server skill packet
			ClientInputPacket evadeSkillPacket = game->createSkillPacket(NULL_POINT, adjustedSkill.skill_id);
			network->sendToServer(evadeSkillPacket);
		}
	}
}

void ClientScene::scroll_callback(GLFWwindow* window, double xoffset, double yoffset) {
	glm::vec3 z_dir = camera->cam_look_at - camera->cam_pos;
	if (!((camera->cam_pos.y < min_scroll && yoffset > 0) || (camera->cam_pos.y > max_scroll && yoffset < 0)))
		camera->cam_look_at -= ((float)-yoffset * glm::normalize(z_dir));
}

void ClientScene::playPreparePhaseBGM() {
	audio.play(glm::vec3(0), PREPARE_PHASE_MUSIC);
}

void ClientScene::playKillPhaseBGM() {
	audio.play(glm::vec3(0), KILL_PHASE_MUSIC);
}

void ClientScene::playFinalRoundBGM() {
	audio.play(glm::vec3(0), FINAL_ROUND_MUSIC);
}

void ClientScene::playCountdown() {
	audio.play(glm::vec3(0), TIMER_AUDIO);
}

void ClientScene::playButtonPress() {
	audio.play(glm::vec3(0), BUTTON_PRESS_AUDIO);
}

void ClientScene::playInvalidButtonPress() {
	audio.play(glm::vec3(0), CANNOT_BUY_ITEM_AUDIO);
}

void ClientScene::playChaching() {
	audio.play(glm::vec3(0), BUY_ITEM_1_AUDIO);
}

void ClientScene::playInvest() {
	audio.play(glm::vec3(0), BUY_ITEM_2_AUDIO);
}

void ClientScene::playRoundOver() {
	audio.play(glm::vec3(0), GAME_OVER_AUDIO);
}

void ClientScene::playKillStreak() {
	audio.play(glm::vec3(0), KILLSTREAK_AUDIO);
}

void ClientScene::playShutdown() {
	audio.play(glm::vec3(0), SHUTDOWN_AUDIO);
}

void ClientScene::playVictory() {
	audio.play(glm::vec3(0), VICTORY_AUDIO);
}

void ClientScene::playTimeup() {
	audio.play(glm::vec3(0), TIMEUP_AUDIO);
}


Point ClientScene::aimDestination(GLFWwindow* window) {
	if (keyboardAim) return clientSceneGraphMap.at(player.root_id)->destination + aimOffset;
	double x, y;
	glfwGetCursorPos(window, &x, &y);
	return viewToWorldCoordTransform(x, y);
}

bool ClientScene::movementLocked() const {
	const auto model = models.at(player.modelType).model;
	return (player.modelType == WARRIOR && isCharging) ||
		model->curr_mode == spawn || model->curr_mode == die ||
		model->animationMode == spawn || model->animationMode == die;
}

void ClientScene::requestMove(Point destination) {
	player.action_state = ACTION_MOVEMENT;
	player.isPrepProjectile = false;
	keyboardAim = false;
	moveQueued = movementLocked();
	if (moveQueued) {
		queuedDestination = destination;
		return;
	}
	network->sendToServer(game->createMovementPacket(destination));
}

void ClientScene::mouse_button_callback(GLFWwindow* window, int button, int action, int mods)
{
	if (button == GLFW_MOUSE_BUTTON_RIGHT && action == GLFW_RELEASE) steering = false;
	if (spectating() || game->currPhase != KILL || !player.isAlive || action != GLFW_PRESS) return;
	if (button == GLFW_MOUSE_BUTTON_RIGHT) {
		double x, y;
		glfwGetCursorPos(window, &x, &y);
		steering = true;
		steerCursor = glm::vec2(x,y);
		steerAt = glfwGetTime() + 0.065;
		requestMove(viewToWorldCoordTransform(x, y));
	}
	if (button == GLFW_MOUSE_BUTTON_LEFT && player.action_state == ACTION_DIRECTIONAL_SKILL &&
		!movementLocked() && attackRecovery <= nanoseconds::zero()) {
		castAimedSkill(aimDestination(window));
	}
}

void ClientScene::castAimedSkill(Point destination) {
	const int index = player.isPrepProjectile ? PROJ_INDEX : DIR_SKILL_INDEX;
	if (player.isSilenced && index == DIR_SKILL_INDEX) return;
	if (glm::distance(destination, clientSceneGraphMap.at(player.root_id)->destination) < 0.01f) return;
	auto skill = player.availableSkills[index];
	const auto adjusted = Skill::calculateSkillBasedOnLevel(skill, skill.level);
	skill_timers[index] = chrono::milliseconds(adjusted.cooldown);
	if (player.isPrepProjectile && player.modelType == ASSASSIN && skillDurationTimer > nanoseconds::zero()) {
		network->sendToServer(game->createSkillPacket(NULL_POINT, VISIBILITY));
		skillDurationTimer = nanoseconds::zero();
	}
	if (player.modelType == WARRIOR && !player.isPrepProjectile) isCharging = true;
	network->sendToServer(game->createSkillPacket(destination, adjusted.skill_id));
	player.action_state = ACTION_MOVEMENT;
	player.isPrepProjectile = false;
}

// SCREEN SPACE: mouse_x and mouse_y are screen space
glm::vec3 ClientScene::viewToWorldCoordTransform(int mouse_x, int mouse_y) {
	if (width <= 0 || height <= 0) return clientSceneGraphMap.at(player.root_id)->destination;
	const glm::dvec4 ndc(2.0 * mouse_x / width - 1, 1 - 2.0 * mouse_y / height, 0, 1);
	const auto world = glm::inverse(glm::dmat4(camera->GetViewProjectMtx())) * ndc;
	const glm::dvec3 eye(camera->cam_pos);
	const auto ray = glm::dvec3(world) / world.w - eye;
	const auto ground = eye - ray * (eye.y / ray.y);
	return Point(ground.x, 0, ground.z);
}


/*
	Deserialize init scene packet from server, initialize player_id, root_id, root. 
*/
int ClientScene::handleInitScenePacket(char * data) {

	// deserialize client id
	int client_id = -1;
	memcpy(&client_id, data, sizeof(unsigned int));
	data += sizeof(unsigned int);

	// deserialize usernames
	for (int i = 0; i < GAME_SIZE; i++) 
	{
		usernames.emplace_back(data, strnlen(data, USERNAME_BYTES));
		data += USERNAME_BYTES;
	}

	// deserialize archetypes
	for (int i = 0; i < GAME_SIZE; i++)
	{
		int d_type = -1;
		memcpy(&d_type, data, sizeof(int));

		ArcheType cur_type = static_cast<ArcheType>(d_type);
		archetypes.push_back(cur_type);
		data += sizeof(int);
	}

	memcpy(&player.player_id, data, sizeof(unsigned int));
	data += sizeof(unsigned int);
	memcpy(&player.root_id, data, sizeof(unsigned int));
	data += sizeof(unsigned int);
	root = Serialization::deserializeSceneGraph(data, clientSceneGraphMap, particleTexture, particleShader);
	if (spectating()) {
		camera->setDestination(Point(82, 0, 33));
		camera->cam_look_at = Point(82, 0, 33);
		camera->cam_pos = camera->cam_look_at + Point(0, 85, 48);
		camera->Update();
	}
	for (int id = 0; id < GAME_SIZE; ++id) {
		for (const auto& entry : clientSceneGraphMap) {
			if (entry.second->model_ids.count(archetypes[id])) arenaPlayers[id] = entry.second;
		}
	}
	if (isPractice()) practiceTarget = arenaPlayers[PRACTICE_TARGET];
	if (!spectating()) camera->snapTo(Point(clientSceneGraphMap.at(player.root_id)->M[3]));

	audio.initListener(glm::vec3(0));
	playKillPhaseBGM();

	return client_id;
}

/*
	Deserialize updated scene graph & leaderboard from server.
*/
void ClientScene::handleServerTickPacket(ServerInputPacket& packet) {
	char* data = packet.data;
	unsigned int sz = 0;

	// deserialize if they client is alive/dead
	bool server_alive = false;
	memcpy(&server_alive, data, sizeof(server_alive));
	sz += sizeof(server_alive);
	data += sizeof(server_alive);

	const bool respawning = server_alive && !player.isAlive;
	// Server tells client they died --> set respawn time
	if (!spectating() && !server_alive && player.isAlive)
	{
		player.isAlive = false;
		steering = false;
		moveQueued = false;
		attackRecovery = nanoseconds::zero();
		player.action_state = ACTION_MOVEMENT;
		player.isPrepProjectile = false;
		std::chrono::seconds sec((int)RESPAWN_TIME);

		respawn_timer = nanoseconds(sec);

		// reset cooldowns
		for (int i = 0; i < skill_timers.size(); i++) skill_timers[i] = nanoseconds::zero();
	}

	// server respawning player (they're alive); client still thinks they're dead
	else if (respawning) {
		player.isAlive = true;
		player.action_state = ACTION_MOVEMENT;
		player.isPrepProjectile = false;
		isCharging = false;
		if (!isArena()) invincibilityTimer = chrono::seconds(INVINCIBILITY_TIME);

	}

	// deserialize client gold
	memcpy(&player.gold, data, sizeof(int));
	sz += sizeof(int);
	data += sizeof(int);

	//deserialize silence
	memcpy(&player.isSilenced, data, sizeof(bool));
	if (player.isSilenced && player.action_state == ACTION_DIRECTIONAL_SKILL && !player.isPrepProjectile) {
		player.action_state = ACTION_MOVEMENT;
		keyboardAim = false;
	}
	sz += sizeof(bool);
	data += sizeof(bool);

	if (isPractice()) {
		memcpy(&practiceShot, data, sizeof(PracticeShot));
		data += sizeof(PracticeShot);
	}
	if (isArena()) {
		for (unsigned id = 0; id < ARENA_SIZE; ++id) {
			memcpy(&arenaAttack[id], data, sizeof(ArenaTell));
			data += sizeof(ArenaTell);
		}
	}

	// deserialize audio
	int numSounds = 0;
	memcpy(&numSounds, data, sizeof(int));
	sz += sizeof(int);
	data += sizeof(int);

	for (int i = 0; i < numSounds; i++) {
		int soundToPlay = 0;
		memcpy(&soundToPlay, data, sizeof(int));
		sz += sizeof(int);
		data += sizeof(int);

		// play the sound
		audio.play(glm::vec3(0), soundToPlay);
	}

	/*int currKill = INT_MAX;
	if (isCharging) currKill = leaderBoard->currentKills[player.player_id];*/

	// deserialize charge
	memcpy(&isCharging, data, sizeof(bool));
	sz += sizeof(bool);
	data += sizeof(bool);
	for (int id = 0; id < GAME_SIZE; ++id)
		if (archetypes[id] == WARRIOR && arenaPlayers[id]) arenaPlayers[id]->isCharging = isCharging;

	//deserialize animation mode
    unordered_map<unsigned int, vector<int>> animationModes;
	unsigned int animation_size = Serialization::deserializeAnimationMode(data, animationModes);
	for (auto p : animationModes) {
		if (p.second[1] == die || p.second[1] == spawn) {
			for (int id = 0; id < GAME_SIZE; ++id)
				if (archetypes[id] == p.first) arenaDead[id] = p.second[1] == die;
		}
		if (isPractice() && p.first == archetypes[PRACTICE_TARGET]) {
			if (p.second[1] == die) targetDown = true;
			if (p.second[1] == spawn) targetDown = false;
		}
		// Cancelling the pose must not allow a faster second attack.
		if (p.first == player.modelType && (p.second[1] == skill_1 || p.second[1] == skill_2)) {
			attackRecovery = chrono::duration_cast<nanoseconds>(dsec(models.at(p.first).model->clipSeconds(p.second[1])));
		}
		models[p.first].model->movementMode = p.second[0];
		if(models[p.first].model->animationMode == -1 || p.second[1] != -1)
			models[p.first].model->animationMode = p.second[1];
	}
	data += animation_size;

	int currKill = leaderBoard->currentKills[player.player_id];

	// deserialize leaderboard
	unsigned int leaderBoard_size = 0;
	leaderBoard_size = Serialization::deserializeLeaderBoard(data, leaderBoard, killstreak_data);
	data += leaderBoard_size;

	if (!spectating() && leaderBoard->currentKills[player.player_id] > currKill) {
		hitUntil = glfwGetTime() + 0.16;
		audio.play(glm::vec3(0), CRACK_AUDIO);
		logger()->debug("you killed somebody");
	}
	while (!leaderBoard->kill_map.empty()) {
		int killer_id = leaderBoard->kill_map.front();
		leaderBoard->kill_map.pop_front();
		int dead_id = leaderBoard->kill_map.front();
		leaderBoard->kill_map.pop_front();
		if (killer_id == player.player_id && arenaPlayers[dead_id]) hitPoint = Point(arenaPlayers[dead_id]->M[3]);

		if (guiStatuses.killUpdates.size() == MAX_KILL_UPDATES) guiStatuses.killUpdates.pop_back();
		guiStatuses.killUpdates.push_front({usernames[killer_id], usernames[dead_id], glfwGetTime() + 3.5});
	}

	if (!leaderBoard->curr_killstreaks.empty()) {
		Window_static::playKillStreak();
	}

	while (!leaderBoard->curr_killstreaks.empty()) {
		int killer_id = leaderBoard->curr_killstreaks.front();
		leaderBoard->curr_killstreaks.pop_front();
		int numStreaks = leaderBoard->curr_killstreaks.front();
		leaderBoard->curr_killstreaks.pop_front();

		string killername = usernames[killer_id];
		string update = killername + "  |  Streak: " + to_string(numStreaks);
		std::chrono::seconds s(TEXT_SHOW_TIME);
		std::chrono::nanoseconds ns(s);
		if (guiStatuses.killStreakUpdates.size() < MAX_KILL_UPDATES) {
			guiStatuses.killStreakUpdates.push_front(make_pair(update, ns));
		}
		else {
			guiStatuses.killStreakUpdates.pop_back();
			guiStatuses.killStreakUpdates.push_front(make_pair(update, ns));
		}
	}


	if (!leaderBoard->curr_shutdowns.empty()) {
		Window_static::playShutdown();
	}
	while (!leaderBoard->curr_shutdowns.empty()) {
		int killer_id = leaderBoard->curr_shutdowns.front();
		leaderBoard->curr_shutdowns.pop_front();
		int dead_id = leaderBoard->curr_shutdowns.front();
		leaderBoard->curr_shutdowns.pop_front();

		string killername = usernames[killer_id];
		string deadname = usernames[dead_id];
		string update = killername + " stopped " + deadname;
		std::chrono::seconds s(TEXT_SHOW_TIME);
		std::chrono::nanoseconds ns(s);
		if (guiStatuses.killStreakUpdates.size() < MAX_KILL_UPDATES) {
			guiStatuses.killStreakUpdates.push_front(make_pair(update, ns));
		}
		else {
			guiStatuses.killStreakUpdates.pop_back();
			guiStatuses.killStreakUpdates.push_front(make_pair(update, ns));
		}
	}
	

	if (player.modelType == WARRIOR && isCharging && leaderBoard->currentKills[player.player_id] > currKill)
		skill_timers[DIR_SKILL_INDEX] = nanoseconds::zero();
   
	root = Serialization::deserializeSceneGraph(data, clientSceneGraphMap, particleTexture, particleShader);
	// The server attaches model 300 to each affected fighter. Use that exact lifetime
	// for the seal instead of drawing the old world-space cross or guessing a timer.
	for (int id = 0; id < GAME_SIZE; ++id) {
		auto* actor = arenaPlayers[id];
		if (!actor) continue;
		// A spawn is a teleport, not a movement step through the arena.
		if (waitingForRound || animationModes.at(archetypes[id])[1] == spawn)
			actor->M[3] = glm::vec4(actor->destination, 1);
		actor->isSilenced = false;
		for (auto childId : actor->children_ids) {
			auto* child = clientSceneGraphMap.at(childId);
			if (child->model_ids.count(300)) {
				child->enabled = false;
				actor->isSilenced = !arenaDead[id];
			}
		}
	}
	const auto tail = packet.size - (data - packet.data);
	const bool wasIncoming = meteorIncoming;
	meteorIncoming = tail == sizeof(meteorCenter) || tail == sizeof(meteorCenter) + sizeof(feedback);
	if (meteorIncoming) {
		memcpy(&meteorCenter, data, sizeof(meteorCenter));
		data += sizeof(meteorCenter);
	}
	const double now = glfwGetTime();
	if (wasIncoming && !meteorIncoming) impactUntil = now + 0.24;
	if (packet.size - (data - packet.data) == sizeof(feedback)) {
		const auto sequence = feedback.moveSequence;
		memcpy(&feedback, data, sizeof(feedback));
		if (!spectating() && sequence != feedback.moveSequence) moveMarkerUntil = now + 0.45;
		if (!player.isAlive && feedback.killer >= 0 && feedback.killer < GAME_SIZE) {
			const int slot = feedback.skill % 10;
			guiStatuses.deathCause = usernames[feedback.killer];
			if (slot >= 1 && slot <= 3) {
				const int key = slot == 1 ? 3 : slot == 2 ? 1 : 0;
				guiStatuses.deathCause += string(" / ") + skillLabel(archetypes[feedback.killer], key);
			}
		}
		for (int id = 0; id < GAME_SIZE; ++id) {
			if (feedback.casts[id] < 0 || !arenaPlayers[id]) continue;
			castTime[id] = now;
			castSkill[id] = feedback.casts[id];
			castOrigin[id] = arenaPlayers[id]->destination;
			if (castSkill[id] == KING_SILENCE) {
				silenceCastAt = now;
				silenceOrigin = castOrigin[id];
			}
		}
	}

	// nullify invisibility state if you're assassin (duh)
	if (player.modelType == ASSASSIN) {
		clientSceneGraphMap[player.root_id]->enabled = true;
	}

	const auto dest = clientSceneGraphMap.at(player.root_id)->destination;
	if (!spectating()) {
		if (waitingForRound || respawning) camera->snapTo(dest);
		else camera->setDestination(dest);
	}
	if (waitingForRound) {
		lastAnimationFrame = now;
		waitingForRound = false;
	}
}


void ClientScene::setRoot(Transform * newRoot) {
	root = newRoot;
}

/*
	Get players gold.
*/
int ClientScene::getPlayerGold() 
{ 
	return player.gold;
}

/*
	Get players skills.
*/
vector<Skill> ClientScene::getPlayerSkills() 
{ 
	return player.availableSkills;
}

/*
	Get players usernames.
*/
vector<string> ClientScene::getUsernames() 
{ 
	return usernames;
}

vector<int> ClientScene::getInvestmentInfo() {
	vector<int> result;
	result.push_back(player.amount_invested);
	result.push_back(player.player_invested_in);
	return result;
}

void ClientScene::clearInvestmentInfo() {
	player.amount_invested = 0;
	player.player_invested_in = NONE;
}

void ClientScene::applyShop(const ShopState& order) {
	player.gold = order.gold;
	for (size_t i = 0; i < player.availableSkills.size(); ++i)
		player.availableSkills[i].level = order.levels[i];
	clearInvestmentInfo();
}

void ClientScene::updatePlayerGold(int curr_gold)
{
	player.gold = curr_gold;
}

void ClientScene::setRoundNumber(int curr_round)
{
	round_number = curr_round;
}