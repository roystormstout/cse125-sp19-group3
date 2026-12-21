#pragma once
#include "../../NuklearInit.h"
#define EVADE_INDEX 0
#define PROJ_INDEX 1
#define OMNI_SKILL_INDEX 2
#define DIR_SKILL_INDEX 3

#define CHEATING_GOLD 45
#define CHEATING_POINTS 3

// Opaque variants of the red theme's surfaces keep text readable over the map.
static const nk_color panelColor = nk_rgb(30, 33, 40);
static const nk_color tileColor = nk_rgb(51, 55, 67);
static const nk_color highlightColor = nk_rgb(255, 215, 112);
static const nk_color textColor = nk_rgb(255, 255, 255);
static const nk_color silenceColor = nk_rgb(229, 176, 255);
static const nk_color silenceInk = nk_rgb(45, 21, 64);

static void silenceSeal(nk_command_buffer* canvas, float x, float y) {
	// Pixel lock shared by the nameplate and the two disabled skill slots.
	nk_fill_rect(canvas, nk_rect(x-12,y-12,24,24), 4, silenceInk);
	nk_stroke_rect(canvas, nk_rect(x-12,y-12,24,24), 4, 2, silenceColor);
	nk_stroke_rect(canvas, nk_rect(x-5,y-8,10,9), 3, 2, textColor);
	nk_fill_rect(canvas, nk_rect(x-8,y-2,16,10), 1, silenceColor);
	nk_fill_rect(canvas, nk_rect(x-2,y,4,5), 1, silenceInk);
}
static const int inset = 12;
static const char* classNames[] = {"Mage", "Assassin", "Warrior", "King"};
static const char* drills[TOTAL_ROUNDS] = {"Aim", "Track", "Dodge", "Duel", "Blitz"};
static const char* drillTips[TOTAL_ROUNDS] = {
	"R + click to shoot",
	"Lead the target",
	"Dodge the line with E",
	"Dodge, then counter",
	"Use cover between dodges"
};
static const char* skillKeys[] = {"Q", "W", "E", "R"};
static const int skillOrder[] = {DIR_SKILL_INDEX, OMNI_SKILL_INDEX, EVADE_INDEX, PROJ_INDEX};

// The server awards one rank per distinct score, including ties.
static int rankAt(const vector<int>& sorted, int index) {
	int rank = 1;
	for (int i = 1; i <= index; ++i) if (sorted[i] != sorted[i-1]) ++rank;
	return rank;
}

static const char* skillLabel(ArcheType type, int slot) {
	const char* primary[] = {"Meteor", "Sprint", "Charge", "Silence"};
	const char* secondary[] = {"Pyroblast", "Invisibility", "Whirlwind", "Royal cross"};
	const char* labels[] = {primary[type-MAGE], secondary[type-MAGE], "Evade", "Projectile"};
	return labels[slot];
}

static int remainingSeconds(nanoseconds time) {
	return time > nanoseconds::zero() ? 1 + chrono::duration_cast<chrono::seconds>(time - nanoseconds(1)).count() : 0;
}

static const struct nk_image* skillIcons(media* art, ArcheType type) {
	switch (type) {
	case WARRIOR: return art->warrior_skills;
	case MAGE: return art->mage_skills;
	case ASSASSIN: return art->assassin_skills;
	default: return art->king_skills;
	}
}

static const char* castInstructions(ArcheType type) {
	return type == MAGE || type == WARRIOR
		? "Aim: Q / R + click     Instant: W / E"
		: "Aim: R + click     Instant: Q / W / E";
}

const char * intToCharArray(int i) {
	string s = std::to_string(i);
	const int n = s.length();
	return s.c_str();
}

// order leaderboard by kills, most first
static void ui_leaderboard(struct nk_context *ctx, struct media *media,
	LeaderBoard* leaderBoard, vector<string> usernames, vector<ArcheType> archetypes ) {

	// order kills, usernames, and archetypes by client with most kills first...
	vector<int> kills;							
	vector<string> ordered_usernames;		
	vector<ArcheType> ordered_types;	
	vector<int> curKills = leaderBoard->currentKills;

	// make parallel arrays 'kills' & 'ordered_usernames' having same index for players based on number of kills

	for ( int i = 0; i < GAME_SIZE; i++)
	{
		// find max element in list; get total kills for that player
		auto it = std::max_element(curKills.begin(), curKills.end());
		int index = it - curKills.begin();
		int numKills = *it;

		// add next client with most kills username, kills & archetype
		ordered_usernames.push_back(usernames[index]);
		ordered_types.push_back(archetypes[index]);
		kills.push_back(numKills);

		*it = -1;		// reset current max to -1
	}
	nk_style_set_font(ctx, &(media->font_22->handle));
	if (nk_begin(ctx, "Leaderboard", nk_rect(10, 10, 300, 300),
		NK_WINDOW_BORDER | NK_WINDOW_MINIMIZABLE | NK_WINDOW_TITLE))
	{
		static const float lbratio[] = { 0.2f, 0.12f, 0.40f,0.28f };  /* 0.3 + 0.4 + 0.3 = 1 */
		nk_layout_row(ctx, NK_DYNAMIC, 45, 4, lbratio);
		nk_label(ctx, "Rank", NK_TEXT_LEFT);
		nk_spacing(ctx, 1);
		// username & points
		nk_label(ctx, "Name", NK_TEXT_LEFT);
		nk_label(ctx, "Kills", NK_TEXT_LEFT);
		for (int i = 0; i < GAME_SIZE; i++) {

			const char * player_id;
			string s = std::to_string(rankAt(kills, i));
			player_id = s.c_str();
			const char * player_point;

			// total kills for player
			string point_s = std::to_string(kills[i]);
			player_point = point_s.c_str();

			nk_layout_row(ctx, NK_DYNAMIC, 36, 4, lbratio);
			nk_label(ctx, player_id, NK_TEXT_LEFT);

			switch (ordered_types[i])	// archetype icon on leaderboard
			{
				case MAGE	 : nk_image(ctx, media->mage);	  break;
				case ASSASSIN: nk_image(ctx, media->assasin); break;
				case WARRIOR : nk_image(ctx, media->warrior); break;
				case KING	 : nk_image(ctx, media->king);	  break;
			}
			
			// username & points
			nk_label(ctx, ordered_usernames[i].c_str(),  NK_TEXT_LEFT);
			nk_label(ctx, player_point,  NK_TEXT_LEFT);
		}

	}
	nk_end(ctx);

	nk_style_set_font(ctx, &(glfw.atlas.default_font->handle));
}

static void ui_killphase_header(struct nk_context *ctx, struct media *media, int width, int height, int roundnum, ScenePlayer * player, LeaderBoard * leaderBoard, guiStatus gStatus) {
	struct nk_style *s = &ctx->style;
	nk_style_push_color(ctx, &s->window.background, nk_rgba(0, 0, 0, 0));
	nk_style_push_style_item(ctx, &s->window.fixed_background, nk_style_item_color(panelColor));
	if (nk_begin(ctx, "kill_player_info", nk_rect(10, 310, 220, 208),
		NK_WINDOW_NO_SCROLLBAR))
	{
		static const float kill_ratio[] = { 0.3f,0.3f, 0.4f };  /* 0.3 + 0.4 + 0.3 = 1 */
		string roundStr = "ROUND: " + std::to_string(roundnum);
		const char * round_char = roundStr.c_str();

		string goldStr = std::to_string(player->gold);
		string vicPtsStr = std::to_string(leaderBoard->currPoints[player->player_id]);
		const char * gold_char = goldStr.c_str();
		const char * vic_char = vicPtsStr.c_str();
		nk_style_set_font(ctx, &(media->font_48->handle));
		nk_layout_row_dynamic(ctx, 65, 1);
		nk_label(ctx, round_char, NK_TEXT_RIGHT | NK_TEXT_ALIGN_CENTERED);
		nk_style_set_font(ctx, &(glfw.atlas.default_font->handle));

		nk_layout_row(ctx, NK_DYNAMIC, 116,3, kill_ratio);

		nk_spacing(ctx, 1);
		if (nk_group_begin(ctx, "icons", NK_WINDOW_NO_SCROLLBAR)) { // column 1
			nk_layout_row_static(ctx, 36, 36, 1);
			nk_image(ctx, media->gold);
			nk_layout_row_static(ctx, 20, 1, 1);
			nk_layout_row_static(ctx, 36, 36, 1);
			nk_image(ctx, media->points);
		}
		nk_group_end(ctx);

		if (nk_group_begin(ctx, "nums", NK_WINDOW_NO_SCROLLBAR)) { // column 1
			nk_layout_row_static(ctx, 36, 36, 1);
			nk_label(ctx, gold_char, NK_TEXT_RIGHT | NK_TEXT_ALIGN_CENTERED);
			nk_layout_row_static(ctx, 20, 1, 1);
			nk_layout_row_static(ctx, 36, 36, 1);
			nk_text(ctx, vic_char, strlen(vic_char), NK_TEXT_RIGHT | NK_TEXT_ALIGN_CENTERED);
		}
		nk_group_end(ctx);
	}
	nk_end(ctx);
	nk_style_pop_color(ctx);
	nk_style_pop_style_item(ctx);
}

static void ui_skills(struct nk_context *ctx, struct media *media, int width, int height, ScenePlayer * player, const vector<nanoseconds>& skill_timers) {
	/*
	Q --> Directional Skill (with the exception of King)
	W --> Omni Directional Skill
	E --> Evade (omni)
	R --> Projectile (directional)

	*******    In meta_data.json    ******
	Skills MUST be in the order of: evade (0), projectile (1), omni (2), directional (3)
	*/
	const auto type = player->modelType;
	const auto icons = skillIcons(media, type);
	const auto muted = type == WARRIOR ? media->warrior_silenced : type == MAGE ? media->mage_silenced :
		type == ASSASSIN ? media->assassin_silenced : media->king_silenced;
	const int barWidth = 272, barHeight = 96;
	nk_style_push_style_item(ctx, &ctx->style.window.fixed_background, nk_style_item_color(nk_rgba(15, 16, 30, 230)));
	if (nk_begin(ctx, "skills", nk_rect((width-barWidth)/2, height-barHeight-inset, barWidth, barHeight),
		NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_NO_INPUT)) {
		auto* canvas = nk_window_get_canvas(ctx);
		const auto* font = &media->font_32->handle;
		const auto* keyFont = &media->font_22->handle;
		const auto gold = highlightColor;
		const auto ice = nk_rgb(134, 213, 241);
		const auto classTint = type == MAGE ? nk_rgb(255, 165, 100) : type == ASSASSIN ?
			nk_rgb(197, 163, 255) : type == WARRIOR ? ice : gold;
		nk_layout_row_dynamic(ctx, 78, 4);
		for (int i = 0; i < 4; ++i) {
			const auto bounds = nk_widget_bounds(ctx);
			nk_spacing(ctx, 1);
			const auto icon = nk_rect(bounds.x + (bounds.w-52)/2, bounds.y, 52, 52);
			const auto remaining = skill_timers[skillOrder[i]];
			const bool aiming = player->action_state == ACTION_DIRECTIONAL_SKILL && i == (player->isPrepProjectile ? 3 : 0);
			const bool disabled = i < 2 && player->isSilenced;
			const auto tint = i == 2 ? ice : classTint;
			nk_draw_image(canvas, icon, disabled ? &muted[i] : &icons[i], tint);
			if (remaining > nanoseconds::zero()) {
				auto& skill = player->availableSkills[skillOrder[i]];
				const auto cooldown = Skill::calculateSkillBasedOnLevel(skill, skill.level).cooldown;
				const float fraction = glm::clamp(chrono::duration<float, std::milli>(remaining).count() / cooldown, 0.f, 1.f);
				nk_fill_rect(canvas, icon, 0, nk_rgba(10, 12, 25, 158));
				nk_fill_rect(canvas, nk_rect(icon.x, icon.y, icon.w, icon.h*fraction), 0, nk_rgba(10, 12, 25, 110));
				nk_fill_rect(canvas, nk_rect(icon.x, icon.y+icon.h-3, icon.w*(1-fraction), 3), 0, tint);
				const string seconds = to_string(remainingSeconds(remaining));
				const auto len = font->width(font->userdata, font->height, seconds.c_str(), seconds.size());
				nk_draw_text(canvas, nk_rect(icon.x+(icon.w-len)/2, icon.y+9, len+2, 34),
					seconds.c_str(), seconds.size(), font, nk_rgba(0,0,0,0), textColor);
			}
			if (disabled) {
				nk_fill_rect(canvas, icon, 0, nk_rgba(67, 20, 97, 116));
				nk_stroke_rect(canvas, nk_rect(icon.x-1,icon.y-1,54,54), 1, 2, silenceColor);
				const bool cooling = remaining > nanoseconds::zero();
				silenceSeal(canvas, icon.x+(cooling ? 44 : 26), icon.y+(cooling ? 8 : 26));
			} else if (aiming) nk_stroke_rect(canvas, nk_rect(icon.x-2, icon.y-2,56,56), 0, 3, gold);
			nk_draw_text(canvas, nk_rect(icon.x+20,icon.y+54,20,24),skillKeys[i],1,keyFont,
				nk_rgba(0,0,0,0),disabled ? silenceColor : aiming ? gold : textColor);
		}
		if (player->isSilenced) {
			const auto label = nk_rect((width-barWidth)/2+8, height-barHeight-inset+61, 124, 27);
			nk_fill_rect(canvas, label, 2, silenceInk);
			const float len = keyFont->width(keyFont->userdata, keyFont->height, "SILENCED", 8);
			nk_draw_text(canvas, nk_rect(label.x+(label.w-len)/2,label.y+2,len+2,23),
				"SILENCED", 8, keyFont, silenceInk, silenceColor);
		}
	}
	nk_end(ctx);
	nk_style_set_font(ctx, &(glfw.atlas.default_font->handle));
	nk_style_pop_style_item(ctx);
}


static void ui_prepare_title(struct nk_context *ctx, struct media *media, int width, int height, char * title, ClientGame * game) {
		nk_layout_row_static(ctx, height*0.042, 10, 1);
		static const float ratio[] = { 0.5f, 0.5f };
		nk_style_set_font(ctx, &(media->font_64->handle));
		nk_layout_row(ctx, NK_DYNAMIC, 65, 2, ratio);
		nk_text(ctx, title, strlen(title), NK_TEXT_CENTERED);

		if (game->prepareTimer > std::chrono::seconds::zero()) {
			auto timeExpr = chrono::duration_cast<chrono::seconds>(game->prepareTimer);
			int minutes = timeExpr.count() / 60;
			int seconds = timeExpr.count() % 60;
			char buf[100];
			if (seconds < 10) {
				sprintf(buf, "%d:0%d", minutes, seconds);
				if (minutes == 0) {
					ctx->style.text.color = nk_rgba(255, 55, 55, 255);
				}
			}
			else {
				sprintf(buf, "%d:%d", minutes, seconds);
				ctx->style.text.color = nk_rgba(255, 255, 255, 255);
			}
			const char* result = (const char *)buf;
			nk_text(ctx, result, strlen(result), NK_TEXT_CENTERED);
		}
		else {
			game->switchPhase();
		}
		// reset to white
		ctx->style.text.color = nk_rgba(255, 255, 255, 255);
		nk_spacing(ctx, 1);
		nk_style_set_font(ctx, &(glfw.atlas.default_font->handle));
}

static void
winner_layout(struct nk_context *ctx, struct media *media, int width, int height,
	LeaderBoard* leaderBoard, vector<string> usernames, vector<ArcheType> archetypes, ClientGame* game) {

	// ordered usernames, types, and points for global points leader board
	vector<string> ordered_usernames_global;
	vector<int> points_copy = leaderBoard->currPoints;

	// order global points leaderboard in order of highest points 
	for (int i = 0; i < GAME_SIZE; i++)
	{
		// find max element in list; get total points for that player
		auto it = std::max_element(points_copy.begin(), points_copy.end());
		int index = it - points_copy.begin();
		int numPoints = *it;

		ordered_usernames_global.push_back(usernames[index]);					// add username to ordered index

		*it = -1;		// reset current max to -1
	}
	if (game->prepareTimer > std::chrono::seconds::zero()) {
		set_style(ctx, THEME_BLACK);
		if (nk_begin(ctx, "final_victory", nk_rect(0,0, width , height),
			NK_WINDOW_NO_SCROLLBAR)) {
			nk_layout_row_static(ctx, 0.15*height, 1, 1);
			nk_style_set_font(ctx, &(media->font_64->handle));
			nk_layout_row_dynamic(ctx, 80, 1);
			const int best = *std::max_element(leaderBoard->currPoints.begin(), leaderBoard->currPoints.end());
			const int tied = std::count(leaderBoard->currPoints.begin(), leaderBoard->currPoints.end(), best);
			nk_label(ctx, tied == 1 ? "WINNER" : "TIED FOR FIRST", NK_TEXT_CENTERED);
			nk_layout_row_dynamic(ctx, 80, 1);
			for (int i = 0; i < tied; ++i) nk_label(ctx, ordered_usernames_global[i].c_str(), NK_TEXT_CENTERED);
			nk_style_set_font(ctx, &(glfw.atlas.default_font->handle));
		}
		nk_end(ctx);
		
	}
	else {
		game->switchPhase();
	}
}

static void practiceSummary(nk_context* ctx, media* art, int width, int height, ClientGame* game) {
	int cleared = 0, flawless = 0;
	for (int i = 0; i < TOTAL_ROUNDS; ++i) {
		if (game->practiceHits[i] >= PRACTICE_GOAL) {
			++cleared;
			if (game->practiceDeaths[i] == 0) ++flawless;
		}
	}
	set_style(ctx, THEME_RED);
	ctx->style.window.fixed_background = nk_style_item_color(panelColor);
	if (nk_begin(ctx, "Practice complete", nk_rect(0, 0, width, height), NK_WINDOW_NO_SCROLLBAR)) {
		nk_layout_row_dynamic(ctx, MAX(1, (height-488)/2), 1);
		nk_spacing(ctx, 1);
		nk_style_set_font(ctx, &art->font_48->handle);
		nk_layout_row_dynamic(ctx, 64, 1);
		nk_label_colored(ctx, "Practice complete", NK_TEXT_CENTERED, highlightColor);
		nk_style_set_font(ctx, &art->font_32->handle);
		nk_layout_row_dynamic(ctx, 52, 1);
		const string score = to_string(cleared) + " of " + to_string(TOTAL_ROUNDS) + " drills cleared   |   " + to_string(flawless) + " flawless";
		nk_label(ctx, score.c_str(), NK_TEXT_CENTERED);
		for (int i = 0; i < TOTAL_ROUNDS; ++i) {
			nk_layout_row_dynamic(ctx, 44, 4);
			nk_label(ctx, drills[i], NK_TEXT_CENTERED);
			nk_label(ctx, (to_string(game->practiceHits[i]) + " hits").c_str(), NK_TEXT_CENTERED);
			nk_label(ctx, (to_string(game->practiceDeaths[i]) + " deaths").c_str(), NK_TEXT_CENTERED);
			nk_label_colored(ctx, game->practiceHits[i] < PRACTICE_GOAL ? "Incomplete" :
				game->practiceDeaths[i] ? "Cleared" : "Flawless", NK_TEXT_CENTERED, highlightColor);
		}
		nk_layout_row_dynamic(ctx, 56, 1);
		nk_label(ctx, "Esc to exit", NK_TEXT_CENTERED);
	}
	nk_end(ctx);
}

static void
summary_layout(struct nk_context *ctx, struct media *media, int width, int height,
	LeaderBoard* leaderBoard, vector<string> usernames, vector<ArcheType> archetypes, ClientGame* game) {
	if (isPractice()) {
		practiceSummary(ctx, media, width, height, game);
		return;
	}
	// ordered usernames, types, and points for global points leader board
	vector<string> ordered_usernames_global;
	vector<ArcheType> ordered_types_global;
	vector<int> ordered_points_global;
	vector<int> ordered_kill_global;
	vector<int> points_copy = leaderBoard->currPoints;
	vector<string> placements = { "1st", "2nd", "3rd", "4th" };
	// order global points leaderboard in order of highest points 
	for (int i = 0; i < GAME_SIZE; i++)
	{
		// find max element in list; get total points for that player
		auto it = std::max_element(points_copy.begin(), points_copy.end());
		int index = it - points_copy.begin();
		int numPoints = *it;

		ordered_usernames_global.push_back(usernames[index]);					// add username to ordered index
		ordered_types_global.push_back(archetypes[index]);						// add type to ordered index
		ordered_points_global.push_back(leaderBoard->currPoints[index]);		// add points to ordered index
		ordered_kill_global.push_back(leaderBoard->globalKills[index]);			// add gold to ordered index

		*it = -1;		// reset current max to -1
	}
	set_style(ctx, THEME_BLACK);
	const static float finalRatio[] = { 0.17f, 0.17f, 0.17f, 0.17f, 0.32f };
	if (nk_begin(ctx, "final_summary", nk_rect(0, 0, width, height),
		NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BORDER)) {
		nk_layout_row(ctx, NK_DYNAMIC, height-100, 5, finalRatio);
		for (int i = 0; i < GAME_SIZE; i++) {
			if (nk_group_begin(ctx, placements[i].c_str(), NK_WINDOW_NO_SCROLLBAR)) {
				const int place = rankAt(ordered_points_global, i);
				nk_style_set_font(ctx, &media->font_48->handle);
				nk_layout_row_dynamic(ctx, 60, 1);
				nk_label_colored(ctx, placements[place-1].c_str(), NK_TEXT_LEFT, place == 1 ? highlightColor : textColor);
				nk_style_set_font(ctx, &media->font_22->handle);
				const int portrait = MIN(120, width/10);
				nk_layout_row_static(ctx, portrait, portrait, 1);
				if (ordered_types_global[i] == MAGE)
					nk_image(ctx, media->mage);
				else if (ordered_types_global[i] == WARRIOR)
					nk_image(ctx, media->warrior);
				else if (ordered_types_global[i] == ASSASSIN)
					nk_image(ctx, media->assasin);
				else
					nk_image(ctx, media->king);
				nk_layout_row_dynamic(ctx, 36, 1);
				nk_label(ctx, ordered_usernames_global[i].c_str(), NK_TEXT_LEFT);
				nk_label_colored(ctx, (to_string(ordered_points_global[i]) + " pts").c_str(), NK_TEXT_LEFT, highlightColor);
				nk_label(ctx, (to_string(ordered_kill_global[i]) + " kills").c_str(), NK_TEXT_LEFT);
				nk_group_end(ctx);
			}
		}

		if (nk_group_begin(ctx, "sudoNerds", 0)) {
			nk_style_set_font(ctx, &media->font_32->handle);
			nk_layout_row_dynamic(ctx, 60, 1);
			nk_label(ctx, "Sudo_Nerds", NK_TEXT_LEFT);
			nk_style_set_font(ctx, width >= 1200 ? &media->font_22->handle : &media->font_18->handle);
			nk_layout_row_dynamic(ctx, 48, 2);
			nk_label(ctx, "Graphics: ", NK_TEXT_LEFT);
			nk_label(ctx, "Lingfeng Guo", NK_TEXT_LEFT);

			nk_layout_row_dynamic(ctx, 48, 2);			
			nk_label(ctx, "", NK_TEXT_LEFT);
			nk_label(ctx, "Jianhan Xu", NK_TEXT_LEFT);

			nk_layout_row_dynamic(ctx, 48, 2);
			nk_label(ctx, "Network: ", NK_TEXT_LEFT);
			nk_label(ctx, "Joshua Chao", NK_TEXT_LEFT);

			nk_layout_row_dynamic(ctx, 48, 2);
			nk_label(ctx, "", NK_TEXT_LEFT);
			nk_label(ctx, "Yi Hui Chen", NK_TEXT_LEFT);

			nk_layout_row_dynamic(ctx, 48, 2);
			nk_label(ctx, "", NK_TEXT_LEFT);
			nk_label(ctx, "Xiaoqi Jiang", NK_TEXT_LEFT);


			nk_layout_row_dynamic(ctx, 48, 2);
			nk_label(ctx, "", NK_TEXT_LEFT);
			nk_label(ctx, "Aldo Malkhassian", NK_TEXT_LEFT);

			nk_layout_row_dynamic(ctx, 48, 2);
			nk_label(ctx, "Music: ", NK_TEXT_LEFT);
			nk_label(ctx, "Clark Phan", NK_TEXT_LEFT);
			nk_group_end(ctx);
		}
		nk_style_set_font(ctx, &glfw.atlas.default_font->handle);
	}
	nk_end(ctx);

}


static void ui_kill_info(struct nk_context *ctx, struct media *media, int width, int height, ClientGame * game, guiStatus & gStatus) {
	if (isPractice() || gStatus.killUpdates.empty()) return;
	nk_style_set_font(ctx, &media->font_22->handle);
	nk_style_push_style_item(ctx, &ctx->style.window.fixed_background, nk_style_item_color(panelColor));
	if (nk_begin(ctx, "kill_info_updates", nk_rect(width-284, inset, 272, 16+32*gStatus.killUpdates.size()),
		NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_NO_INPUT)) {
		for (const auto& event : gStatus.killUpdates) {
			nk_layout_row_dynamic(ctx, 28, 1);
			const float alpha = glm::clamp(float(event.expires - glfwGetTime()) * 2.0f, 0.0f, 1.0f);
			nk_label_colored(ctx, (event.killer + "  >  " + event.victim).c_str(), NK_TEXT_CENTERED,
				nk_rgba(255, 255, 255, int(alpha * 255)));
		}
	}
	nk_end(ctx);
	nk_style_pop_style_item(ctx);
	nk_style_set_font(ctx, &glfw.atlas.default_font->handle);
}


static void ui_kill_timer(nk_context* ctx, media* art, ClientGame* game) {
	const int seconds = remainingSeconds(game->prepareTimer);
	char timer[16];
	const int count = sprintf(timer, "%d:%02d", seconds / 60, seconds % 60);
	const auto* font = &art->font_48->handle;
	const auto bounds = nk_window_get_bounds(ctx);
	const float width = font->width(font->userdata, font->height, timer, count);
	auto box = nk_rect(bounds.x + (bounds.w-width)*.5f, bounds.y + 10, width+2, 48);
	auto* canvas = nk_window_get_canvas(ctx);
	const auto clear = nk_rgba(0,0,0,0);
	nk_draw_text(canvas, box, timer, count, font, clear, nk_rgb(6,8,15));
	box.y -= 2;
	nk_draw_text(canvas, box, timer, count, font, clear, seconds <= TIMER_COUNTDOWN ? highlightColor : textColor);
	if (!seconds && isLocalMatch()) game->switchPhase();
}

static bool skill_info_page(struct nk_context *ctx, struct media *media, int width, int height, ClientGame * game, int seconds) {
	struct nk_style *s = &ctx->style;

	const char* primaryTips[] = {"Blast the marked area", "Burst of speed",
		"Rush in. Kills reset Q", "Disable nearby Q / W"};
	const char* secondaryTips[] = {"Ring of fire", "Shooting breaks stealth",
		"Strike nearby rivals", "Four-way strike"};
	const int index = game->lobbyClass - MAGE;
	const char* tips[] = {primaryTips[index], secondaryTips[index], "Brief dodge", "Ranged shot"};
	const auto icons = skillIcons(media, game->lobbyClass);
	nk_style_push_style_item(ctx, &s->window.fixed_background, nk_style_item_image(media->prepare_background));
	nk_begin(ctx, "SKILL_INFO", nk_rect(0, 0, width, height),
		NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND | NK_WINDOW_NO_INPUT);
	nk_end(ctx);
	nk_style_pop_style_item(ctx);
	const bool compact = height < 760 || width < 1080;
	const int w = MIN(width - 2*inset, compact ? 840 : 1080);
	const int h = compact ? 480 : 620;
	bool ready = false;
	nk_style_push_style_item(ctx, &s->window.fixed_background, nk_style_item_color(panelColor));
	if (nk_begin(ctx, "Guide actions", nk_rect((width-w)/2, (height-h)/2, w, h), NK_WINDOW_NO_SCROLLBAR)) {
		nk_style_set_font(ctx, compact ? &media->font_32->handle : &media->font_48->handle);
		nk_layout_row_dynamic(ctx, compact ? 48 : 64, 1);
		nk_label(ctx, (string(classNames[index]) + " skills").c_str(), NK_TEXT_CENTERED);
		const int icon = compact ? 52 : 72;
		nk_style_set_font(ctx, compact ? &media->font_22->handle : &media->font_32->handle);
		for (int i = 0; i < 4; ++i) {
			nk_layout_row_begin(ctx, NK_STATIC, icon, 5);
			nk_layout_row_push(ctx, w/18);
			nk_spacing(ctx, 1);
			nk_layout_row_push(ctx, icon);
			nk_image(ctx, icons[i]);
			nk_layout_row_push(ctx, w/14);
			nk_label_colored(ctx, skillKeys[i], NK_TEXT_CENTERED, highlightColor);
			nk_layout_row_push(ctx, w/5);
			nk_label_colored(ctx, skillLabel(game->lobbyClass, i), NK_TEXT_LEFT, textColor);
			nk_layout_row_push(ctx, w*0.55f);
			nk_label(ctx, tips[i], NK_TEXT_LEFT);
			nk_layout_row_end(ctx);
		}
		nk_layout_row_dynamic(ctx, compact ? 36 : 48, 1);
		nk_label_colored(ctx, castInstructions(game->lobbyClass), NK_TEXT_CENTERED, highlightColor);
		nk_label(ctx, "Move: right-click / arrows     Help: F1", NK_TEXT_CENTERED);
		if (seconds == 0) {
			nk_label(ctx, isArena() ? "5 rounds. Most points wins." : "3 hits per drill", NK_TEXT_CENTERED);
			const float buttons[] = {0.42f, 0.58f};
			nk_layout_row(ctx, NK_DYNAMIC, compact ? 48 : 64, 2, buttons);
			auto back = ctx->style.button;
			back.normal = nk_style_item_color(tileColor);
			if (nk_button_label_styled(ctx, &back, "Change class  [Esc]")) game->previewing = false;
			ready = nk_button_label(ctx, !isLocalMatch() ? "Ready up  [Space]" :
				isArena() ? "Enter arena  [Space]" : "Start practice  [Space]");
		} else {
			nk_label(ctx, ("Match starts in " + to_string(seconds) + "s").c_str(), NK_TEXT_CENTERED);
		}
	}
	nk_end(ctx);
	nk_style_pop_style_item(ctx);
	nk_style_set_font(ctx, &glfw.atlas.default_font->handle);
	return ready;
}

static void practiceStatus(nk_context* ctx, media* art, ClientGame* game, int hits, int gold) {
	nk_style_set_font(ctx, &art->font_22->handle);
	if (nk_begin(ctx, "Practice", nk_rect(inset, inset, 264, 112), NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR)) {
		nk_layout_row_dynamic(ctx, 28, 1);
		const string round = to_string(game->round_number) + "/" + to_string(TOTAL_ROUNDS) + "   |   " + drills[game->round_number-1];
		nk_label(ctx, round.c_str(), NK_TEXT_LEFT);
		const string score = hits >= PRACTICE_GOAL ? "Goal met!   Hits: " + to_string(hits) : "Hit the target: " + to_string(hits) + "/" + to_string(PRACTICE_GOAL);
		nk_label_colored(ctx, score.c_str(), NK_TEXT_LEFT, highlightColor);
		nk_label(ctx, ("Gold: " + to_string(gold) + "   |   F1: Help").c_str(), NK_TEXT_LEFT);
	}
	nk_end(ctx);
}

static void arenaStatus(nk_context* ctx, media* art, ClientGame* game, ScenePlayer* player,
	LeaderBoard* board, const vector<string>& names) {
	nk_style_set_font(ctx, &art->font_22->handle);
	if (!spectating() && glfwGetKey(glfw.win, GLFW_KEY_TAB) != GLFW_PRESS) {
		if (nk_begin(ctx, "Round", nk_rect(inset, inset, 230, 76), NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR)) {
			nk_layout_row_dynamic(ctx, 26, 2);
			nk_label_colored(ctx, ("Round " + to_string(game->round_number) + "/5").c_str(), NK_TEXT_LEFT, highlightColor);
			nk_label(ctx, "Tab: stats", NK_TEXT_RIGHT);
			const int kills = board->currentKills[player->player_id];
			nk_label(ctx, (to_string(kills) + (kills == 1 ? " kill" : " kills")).c_str(), NK_TEXT_LEFT);
			nk_label_colored(ctx, (to_string(player->gold) + " gold").c_str(), NK_TEXT_RIGHT, highlightColor);
		}
		nk_end(ctx);
		return;
	}
	if (nk_begin(ctx, "Free-for-all", nk_rect(inset, inset, 260, 212), NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR)) {
		int order[] = {0, 1, 2, 3};
		std::stable_sort(std::begin(order), std::end(order), [&](int a, int b) {
			return board->currentKills[a] > board->currentKills[b];
		});
		const float columns[] = {0.42f, 0.26f, 0.32f};
		nk_layout_row(ctx, NK_DYNAMIC, 28, 3, columns);
		nk_label(ctx, spectating() ? "CPU FFA" : ("Round " + to_string(game->round_number) + "/5").c_str(), NK_TEXT_LEFT);
		nk_label(ctx, "Kills", NK_TEXT_RIGHT);
		nk_label(ctx, spectating() ? "Deaths" : "Pts", NK_TEXT_RIGHT);
		for (int id : order) {
			const bool ownPlayer = !spectating() && id == game->client_id;
			const auto color = ownPlayer ? highlightColor : textColor;
			nk_layout_row(ctx, NK_DYNAMIC, 28, 3, columns);
			nk_label_colored(ctx, (ownPlayer ? "> " + names[id] : names[id]).c_str(), NK_TEXT_LEFT, color);
			nk_label_colored(ctx, to_string(board->currentKills[id]).c_str(), NK_TEXT_RIGHT, color);
			nk_label_colored(ctx, to_string(spectating() ? board->currentDeaths[id] : board->currPoints[id]).c_str(), NK_TEXT_RIGHT, color);
		}
		nk_layout_row_dynamic(ctx, 28, 1);
		nk_label_colored(ctx, spectating() ? "Esc: exit" :
			("Gold: " + to_string(player->gold) + "   |   F1: help").c_str(), NK_TEXT_LEFT, highlightColor);
	}
	nk_end(ctx);
}

static void combatControls(nk_context* ctx, media* art, int width, int height, ScenePlayer* player, ClientGame* game,
	int hits, const vector<nanoseconds>& timers) {
	const bool help = game->showControls;
	const bool aiming = player->action_state == ACTION_DIRECTIONAL_SKILL;
	if (!help && !aiming && !isPractice()) return;
	const int w = MIN(width - 2 * inset, help ? 520 : 320);
	const int h = help ? 144 : 48;
	nk_style_set_font(ctx, &art->font_22->handle);
	if (nk_begin(ctx, "Controls", nk_rect((width-w)/2, height-116-h, w, h), NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR)) {
		nk_layout_row_dynamic(ctx, 28, 1);
		string prompt = drillTips[game->round_number - 1];
		if (aiming) prompt = "Click: cast    Esc: cancel";
		else if (help) prompt = "Hold right-click: steer    S: stop";
		else if (hits >= PRACTICE_GOAL) prompt = "Space: finish drill";
		else if (game->round_number == 1 && timers[PROJ_INDEX] > nanoseconds::zero()) {
			const auto seconds = remainingSeconds(timers[PROJ_INDEX]);
			prompt = "R ready in " + to_string(seconds) + "s";
		}
		nk_label_colored(ctx, prompt.c_str(), NK_TEXT_CENTERED, highlightColor);
		if (help) {
			nk_label(ctx, castInstructions(player->modelType), NK_TEXT_CENTERED);
			nk_label(ctx, "Arrows + Enter: cast    Esc: cancel", NK_TEXT_CENTERED);
			nk_label(ctx, "Coral: danger    Gold: your aim", NK_TEXT_CENTERED);
		}
	}
	nk_end(ctx);
}

static void
kill_layout(struct nk_context *ctx, struct media *media, int width, int height, ScenePlayer * player,
	vector<nanoseconds> skill_timers, LeaderBoard* leaderBoard, vector<string> usernames, vector<ArcheType> archetypes,
	ClientGame* game, guiStatus & gStatus) {
	struct nk_style *s = &ctx->style;
	set_style(ctx, THEME_BLACK);
	// Let cover remain visible as the camera moves beneath the clock.
	nk_style_push_style_item(ctx, &s->window.fixed_background, nk_style_item_color(nk_rgba(12,14,22,42)));
	if (nk_begin(ctx, "kill_title", nk_rect(width/2-70, inset, 140, 66),
		NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_NO_INPUT)) {
		ui_kill_timer(ctx, media, game);
	}
	nk_end(ctx);
	nk_style_pop_style_item(ctx);
	nk_style_push_style_item(ctx, &s->window.fixed_background, nk_style_item_color(panelColor));
	if (!gStatus.killStreakUpdates.empty() || game->prepareTimer <= chrono::seconds(1)) {
		nk_style_set_font(ctx, &media->font_22->handle);
		if (nk_begin(ctx, "Streak", nk_rect(width/2-156, 104, 312, 48), NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_NO_INPUT)) {
			nk_layout_row_dynamic(ctx, 28, 1);
			nk_label(ctx, game->prepareTimer <= chrono::seconds(1) ? "Time's up!" :
				gStatus.killStreakUpdates.front().first.c_str(), NK_TEXT_CENTERED);
		}
		nk_end(ctx);
	}
	if (isPractice()) practiceStatus(ctx, media, game, leaderBoard->currentKills[player->player_id], player->gold);
	if (isArena()) arenaStatus(ctx, media, game, player, leaderBoard, usernames);
	if (player->isAlive) combatControls(ctx, media, width, height, player, game, leaderBoard->currentKills[player->player_id], skill_timers);
	nk_style_set_font(ctx, &glfw.atlas.default_font->handle);
	nk_style_pop_style_item(ctx);
	if (!player->isAlive && !spectating()) {
		nk_style_push_style_item(ctx, &s->window.fixed_background, nk_style_item_color(panelColor));
		if (nk_begin(ctx, "Regroup", nk_rect(width/2-160, height-inset-80, 320, 80), NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_NO_INPUT)) {
			nk_style_set_font(ctx, &media->font_22->handle);
			nk_layout_row_dynamic(ctx, 28, 1);
			nk_label_colored(ctx, gStatus.deathCause.c_str(), NK_TEXT_CENTERED, highlightColor);
			nk_label(ctx, gStatus.respawnSeconds ? ("Respawn  " + to_string(gStatus.respawnSeconds) + "s").c_str() : "Returning", NK_TEXT_CENTERED);
		}
		nk_end(ctx);
		nk_style_pop_style_item(ctx);
	}
	if (!spectating() && player->isAlive) ui_skills(ctx, media, width, height, player, skill_timers);
	ui_kill_info(ctx, media, width, height, game, gStatus);
}




static void roomLayout(nk_context* ctx, media* art, int width, int height, ClientGame* game) {
	const bool room = game->phase() == LOBBY && !isLocalMatch();
	const bool lost = game->phase() == LOST;
	const int w = MIN(660, width-2*inset);
	const int h = room ? 426 : 186;
	const int top = room ? MIN(height-h-inset, (height*1.34f-h)/2) : (height-h)/2;
	set_style(ctx, THEME_RED);
	ctx->style.window.fixed_background = nk_style_item_image(art->lobby_background);
	nk_begin(ctx, "Lobby", nk_rect(0,0,width,height), NK_WINDOW_NO_INPUT | NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR);
	nk_end(ctx);
	ctx->style.window.fixed_background = nk_style_item_color(panelColor);
	if (nk_begin(ctx, "Room", nk_rect((width-w)/2,top,w,h), NK_WINDOW_NO_SCROLLBAR)) {
		nk_style_set_font(ctx, &art->font_32->handle);
		nk_layout_row_dynamic(ctx, 46, 1);
		const char* title = lost ? "Connection lost" : room ? (game->promoted ? "Host left. You're now host." : "Free-for-all lobby") :
			game->phase() == SHOP_WAIT ? "Ready for the next round" :
			game->phase() == ROUND_WAIT ? "Round complete" : "Entering arena";
		nk_label_colored(ctx, title, NK_TEXT_CENTERED, highlightColor);
		nk_style_set_font(ctx, &art->font_22->handle);
		nk_layout_row_dynamic(ctx, 34, 1);
		if (room) {
			const auto& lobby = game->lobby;
			const bool host = game->client_id == lobby.host;
			const bool loopback = game->address.find("127.") == 0 || game->address.find("localhost:") == 0;
			if (loopback) nk_label(ctx, ("This PC only: " + game->address).c_str(), NK_TEXT_CENTERED);
			else if (nk_button_label(ctx, (game->address + "   /   Copy address").c_str()))
				glfwSetClipboardString(glfw.win, game->address.c_str());
			const float columns[] = {.2f,.32f,.25f,.23f};
			for (int id=0; id<ARENA_SIZE; ++id) {
				const auto& slot = lobby.slots[id];
				const bool ready = slot.type != NONE;
				nk_layout_row(ctx, NK_DYNAMIC, 46, 4, columns);
				nk_label_colored(ctx, lobby.host == id ? "Host" : "", NK_TEXT_CENTERED, highlightColor);
				const string name = ready ? string(slot.name) + (id == game->client_id ? " (you)" : "") :
					slot.connected ? "Joining" : "Open";
				nk_label(ctx, name.c_str(), NK_TEXT_LEFT);
				nk_label(ctx, ready ? classNames[slot.type-MAGE] : "", NK_TEXT_LEFT);
				nk_label_colored(ctx, ready ? "Ready" : slot.connected ? "Choosing" : "AI fill",
					NK_TEXT_LEFT, ready ? highlightColor : textColor);
			}
			nk_layout_row_dynamic(ctx, 38, 1);
			nk_label(ctx, game->pending ? "Updating lobby..." : !lobby.canStart() ? "Waiting for class choices" :
				host ? "Open slots will be filled by AI." : "Waiting for the host to start", NK_TEXT_CENTERED);
			const float actions[] = {.34f,.29f,.37f};
			nk_layout_row(ctx, NK_DYNAMIC, 48, 3, actions);
			auto back = ctx->style.button;
			back.normal = nk_style_item_color(tileColor);
			if (nk_button_label_styled(ctx, &back, "Change class  [Esc]")) game->lobbyAction(UNREADY);
			if (nk_button_label_styled(ctx, &back, "Leave  [L]")) glfwSetWindowShouldClose(glfw.win, true);
			if (game->canStart()) {
				if (nk_button_label(ctx, "Start match  [Space]")) game->lobbyAction(START_GAME_INFO);
			} else nk_label(ctx, host ? "Not ready" : "Host starts", NK_TEXT_CENTERED);
		} else {
			const char* recovery = isLocalMatch() ? "Restart the game to play again." :
				game->lobby.host == game->client_id ? "Start a new lobby with run-local.cmd host." :
				"Ask the host for a new lobby address.";
			nk_label(ctx, lost ? recovery : isLocalMatch() ? "Loading..." : "Waiting for the other players", NK_TEXT_CENTERED);
			if (lost) {
				nk_layout_row_dynamic(ctx, 48, game->canRejoin ? 2 : 1);
				if (nk_button_label(ctx, "Close  [Esc]")) glfwSetWindowShouldClose(glfw.win, true);
				if (game->canRejoin && nk_button_label(ctx, "New address  [Enter]")) {
					game->exitCode = 45;
					glfwSetWindowShouldClose(glfw.win, true);
				}
			}
		}
	}
	nk_end(ctx);
	nk_style_set_font(ctx, &glfw.atlas.default_font->handle);
}

static void lobby_layout(nk_context* ctx, media* art, int width, int height, ClientGame* game) {
	if (game->phase() != LOBBY || game->inRoom() || (game->pending && isLocalMatch())) {
		roomLayout(ctx, art, width, height, game);
		return;
	}
	static char name[7] = {};
	if (game->previewing) {
		const bool start = skill_info_page(ctx, art, width, height, game, 0) || game->confirmClass;
		game->confirmClass = false;
		if (!start || !game->previewing) return;
		game->previewing = false;
		const string fallback = isLocalMatch() ? "Player" : "P" + to_string(game->client_id+1);
		game->sendCharacterSelection(name[0] ? string(name) : fallback, game->lobbyClass);
		return;
	}
	const char* roles[] = {"Meteor and area damage", "Stealth and speed", "Charge and close combat", "Silence and area control"};
	const struct nk_image icons[] = {art->mage, art->assasin, art->warrior, art->king};
	const bool compact = height < 760 || width < 1000;
	const int w = MIN(800, width - 2 * inset);
	const int icon = compact ? 64 : 96;
	const int h = icon + (compact ? 264 : 320);
	set_style(ctx, THEME_RED);
	ctx->style.window.fixed_background = nk_style_item_image(art->lobby_background);
	nk_begin(ctx, "Lobby", nk_rect(0, 0, width, height), NK_WINDOW_NO_INPUT | NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR);
	nk_end(ctx);
	ctx->style.window.fixed_background = nk_style_item_color(panelColor);
	nk_style_set_font(ctx, compact ? &art->font_22->handle : &art->font_32->handle);
	if (nk_begin(ctx, "Choose class", nk_rect((width-w)/2, (height*1.34f-h)/2, w, h), NK_WINDOW_NO_SCROLLBAR)) {
		nk_layout_row_dynamic(ctx, compact ? 32 : 48, 1);
		nk_label_colored(ctx, !isLocalMatch() ? "Online   /   Choose a class" :
			isPractice() ? "Solo practice   /   Choose a class" : "Free-for-all   /   3 bots", NK_TEXT_CENTERED, highlightColor);
		nk_layout_row_dynamic(ctx, icon + 48, 4);
		for (int i = 0; i < 4; ++i) {
			const auto type = static_cast<ArcheType>(MAGE + i);
			const bool active = game->lobbyClass == type;
			auto style = ctx->style.button;
			if (!active) style.normal = nk_style_item_color(tileColor);
			style.border = active || nk_widget_is_hovered(ctx) ? 3 : 0;
			style.border_color = active ? highlightColor : textColor;
			const auto bounds = nk_widget_bounds(ctx);
			style.text_alignment = NK_TEXT_ALIGN_CENTERED | NK_TEXT_ALIGN_BOTTOM;
			const string label = game->taken(type) ? "Taken" : (active ? "> " : "") + string(classNames[i]);
			if (nk_button_label_styled(ctx, &style, label.c_str()) && !game->taken(type)) game->lobbyClass = type;
			auto canvas = nk_window_get_canvas(ctx);
			nk_draw_image(canvas, nk_rect(bounds.x+(bounds.w-icon)/2, bounds.y+8, icon, icon), &icons[i], textColor);
		}
		nk_layout_row_dynamic(ctx, compact ? 28 : 40, 1);
		if (game->pending) nk_label(ctx, "Joining lobby...", NK_TEXT_CENTERED);
		else if (game->taken(game->lobbyClass)) nk_label(ctx, "Class taken. Choose another class.", NK_TEXT_CENTERED);
		else nk_label(ctx, roles[game->lobbyClass - MAGE], NK_TEXT_CENTERED);
		const float fields[] = {0.36f, 0.28f, 0.36f};
		nk_layout_row(ctx, NK_DYNAMIC, compact ? 36 : 44, 3, fields);
		nk_label(ctx, "Name", NK_TEXT_RIGHT);
		if (game->toggleNameFocus) {
			if (game->editingName) nk_edit_unfocus(ctx);
			else nk_edit_focus(ctx, NK_EDIT_FIELD);
			game->toggleNameFocus = false;
		}
		ctx->style.edit.border = 2;
		ctx->style.edit.border_color = game->editingName ? highlightColor : textColor;
		game->editingName = nk_edit_string_zero_terminated(ctx, NK_EDIT_FIELD, name, sizeof(name), nk_filter_ascii) & NK_EDIT_ACTIVE;
		nk_label(ctx, "Optional", NK_TEXT_LEFT);
		nk_style_set_font(ctx, &art->font_22->handle);
		nk_layout_row_dynamic(ctx, compact ? 32 : 40, 1);
		nk_label(ctx, "Arrows: class     Tab: name     Esc: back", NK_TEXT_CENTERED);
		nk_style_set_font(ctx, compact ? &art->font_22->handle : &art->font_32->handle);
		const float buttons[] = {0.2f, 0.6f, 0.2f};
		nk_layout_row(ctx, NK_DYNAMIC, compact ? 44 : 56, 3, buttons);
		nk_spacing(ctx, 1);
		if (!game->pending && !game->taken(game->lobbyClass)) {
			const string action = string(classNames[game->lobbyClass - MAGE]) + "  [Enter]";
			if (nk_button_label(ctx, action.c_str())) game->confirmClass = true;
		}
	}
	nk_end(ctx);
	nk_style_set_font(ctx, &glfw.atlas.default_font->handle);
	if (game->confirmClass) {
		game->confirmClass = false;
		if (game->pending || game->taken(game->lobbyClass)) return;
		game->previewing = true;
		game->editingName = false;
	}
}

// order leaderboard by kills, most first
static void ui_round_results(struct nk_context *ctx, struct media *media,
	LeaderBoard* leaderBoard, vector<string> usernames, vector<ArcheType> archetypes, int width, int height, ClientGame * game, guiStatus & guiS) {

	// order kills, usernames, and archetypes by client with most kills first...
	vector<int> kills;
	vector<int> deaths;
	vector<string> ordered_usernames;
	vector<ArcheType> ordered_types;
	vector<int> curKills = leaderBoard->currentKills;
	vector<int> curDeaths = leaderBoard->currentDeaths;
	static const float lbratio[] = { 0.30f, 0.08f, 0.025f, 0.10f, 0.1f, 0.395f };  /* 0.3 + 0.4 + 0.3 = 1 */
	static const float globalLBratio[] = { 0.30f, 0.08f, 0.025f, 0.10f, 0.10f, 0.395f };  /* 0.3 + 0.4 + 0.3 = 1 */
	static const float subTitleratio[] = { 0.30f, 0.70f };  /* 0.3 + 0.4 + 0.3 = 1 */
	static const float btnRatio[] = { 0.97f, 0.03f };
	// make parallel arrays 'kills' & 'ordered_usernames' having same index for players based on number of kills
	for (int i = 0; i < GAME_SIZE; i++)
	{
		// find max element in list; get total kills for that player
		auto it = std::max_element(curKills.begin(), curKills.end());
		int index = it - curKills.begin();
		int numKills = *it;

		// add next client with most kills username, kills, points & archetype
		ordered_usernames.push_back(usernames[index]);					// add usernames to ordered index
		ordered_types.push_back(archetypes[index]);						// add types to ordered index
		kills.push_back(numKills);										// add kills to ordered index
		deaths.push_back(curDeaths[index]);								// add deaths to ordered index

		*it = -1;		// reset current max to -1
	}


	// ordered usernames, types, and points for global points leader board
	vector<string> ordered_usernames_global;
	vector<ArcheType> ordered_types_global;
	vector<int> ordered_points_global;
	vector<int> ordered_gold_global;
	vector<int> points_copy = leaderBoard->currPoints;

	// order global points leaderboard in order of highest points 
	for (int i = 0; i < GAME_SIZE; i++)
	{
		// find max element in list; get total points for that player
		auto it = std::max_element(points_copy.begin(), points_copy.end());
		int index = it - points_copy.begin();
		int numPoints = *it;

		ordered_usernames_global.push_back(usernames[index]);					// add username to ordered index
		ordered_types_global.push_back(archetypes[index]);						// add type to ordered index
		ordered_points_global.push_back(leaderBoard->currPoints[index]);		// add points to ordered index
		ordered_gold_global.push_back(leaderBoard->currGold[index]);			// add gold to ordered index

		*it = -1;		// reset current max to -1
	}

	if (nk_begin(ctx, "round result", nk_rect(0, 0, width, height),
		NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND))
	{
		ui_prepare_title(ctx, media, width, height, "Summary", game);
		nk_style_set_font(ctx, &(media->font_64->handle));
		nk_layout_row(ctx, NK_DYNAMIC, height*0.12, 2, subTitleratio);
		nk_spacing(ctx, 1);
		nk_label(ctx, "Round Summary", NK_TEXT_LEFT | NK_TEXT_ALIGN_CENTERED);
		nk_style_set_font(ctx, &(glfw.atlas.default_font->handle));
		nk_layout_row(ctx, NK_DYNAMIC, width*0.02, 6, lbratio);
		nk_spacing(ctx, 1);
		nk_label(ctx, "Rank", NK_TEXT_LEFT);
		nk_spacing(ctx, 1);
		// username & points
		nk_label(ctx, "Name", NK_TEXT_LEFT);
		nk_label(ctx, "Kills", NK_TEXT_LEFT);
		nk_label(ctx, "Deaths", NK_TEXT_LEFT);
		for (int i = 0; i < GAME_SIZE; i++) {

			const char * player_id;
			string s = std::to_string(rankAt(kills, i));
			player_id = s.c_str();
			const char * player_point;

			// total kills for player
			string point_s = std::to_string(kills[i]);
			player_point = point_s.c_str();

			nk_layout_row(ctx, NK_DYNAMIC, width*0.025, 6, lbratio);
			nk_spacing(ctx, 1);
			nk_text(ctx, player_id, strlen(player_id), NK_TEXT_LEFT);
			switch (ordered_types[i])	// archetype icon on leaderboard
			{
			case MAGE: nk_image(ctx, media->mage);	  break;
			case ASSASSIN: nk_image(ctx, media->assasin); break;
			case WARRIOR: nk_image(ctx, media->warrior); break;
			case KING: nk_image(ctx, media->king);	  break;
			}

			// username & points
			nk_text(ctx, ordered_usernames[i].c_str(), strlen(ordered_usernames[i].c_str()), NK_TEXT_LEFT);
			nk_text(ctx, player_point, strlen(player_point), NK_TEXT_LEFT);
			string player_d = std::to_string(deaths[i]);
			const char * player_death = player_d.c_str();
			nk_text(ctx, player_death, strlen(player_death), NK_TEXT_LEFT);
		}
		nk_style_set_font(ctx, &(media->font_64->handle));
		nk_layout_row(ctx, NK_DYNAMIC, height*0.12, 2, subTitleratio);
		nk_spacing(ctx, 1);
		nk_label(ctx, "Overall Summary", NK_TEXT_LEFT | NK_TEXT_ALIGN_CENTERED);
		nk_style_set_font(ctx, &(glfw.atlas.default_font->handle));
		nk_layout_row(ctx, NK_DYNAMIC, width*0.02, 6, globalLBratio);
		nk_spacing(ctx, 1);
		nk_label(ctx, "Rank", NK_TEXT_LEFT);
		nk_spacing(ctx, 1);
		// username & points
		nk_label(ctx, "Name", NK_TEXT_LEFT);
		nk_label(ctx, "Gold", NK_TEXT_LEFT);
		nk_label(ctx, "Points", NK_TEXT_LEFT);
		for (int i = 0; i < GAME_SIZE; i++) {

			const char * player_id;
			string s = std::to_string(rankAt(ordered_points_global, i));
			player_id = s.c_str();
			const char * player_point;

			// total points for player
			string point_s = std::to_string(ordered_points_global[i]);
			player_point = point_s.c_str();

			// total gold for player
			string gold_s = std::to_string(ordered_gold_global[i]);
			const char * player_gold = gold_s.c_str();

			nk_layout_row(ctx, NK_DYNAMIC, width*0.025, 6, globalLBratio);
			nk_spacing(ctx, 1);
			nk_text(ctx, player_id, strlen(player_id), NK_TEXT_LEFT);

			switch (ordered_types_global[i])	// archetype icon on leaderboard
			{
			case MAGE: nk_image(ctx, media->mage);	  break;
			case ASSASSIN: nk_image(ctx, media->assasin); break;
			case WARRIOR: nk_image(ctx, media->warrior); break;
			case KING: nk_image(ctx, media->king);	  break;
			}

			// TODO: SWITCH OUT WITH REAL SUMMARY PACKETS
			nk_text(ctx, ordered_usernames_global[i].c_str(), strlen(ordered_usernames_global[i].c_str()), NK_TEXT_LEFT);
			nk_text(ctx, player_gold, strlen(player_gold), NK_TEXT_LEFT);   // gold
			nk_text(ctx, player_point, strlen(player_point), NK_TEXT_LEFT); // points
		}

	}
	nk_end(ctx);
	if (nk_begin(ctx, "SwitchPage", nk_rect(0.03*width, 0.9*height, height*0.1, height*0.1),
		NK_WINDOW_NO_SCROLLBAR)) {
		nk_layout_row_static(ctx, height*0.1, height*0.1, 1);
		if (nk_button_image(ctx, media->right_arrow)) {
			Window_static::playButtonPress();
			guiS.currPrepareLayout = 1;
		}
	}
	nk_end(ctx);
}


static void ui_shop_header(struct nk_context *ctx, struct media *media, int width, int height,
	ScenePlayer * player, LeaderBoard * leaderBoard, ClientGame * game) {
	struct nk_style *s = &ctx->style;
	nk_style_push_color(ctx, &s->window.background, nk_rgba(0, 0, 0, 0));
	nk_style_push_style_item(ctx, &s->window.fixed_background, nk_style_item_color(nk_rgba(0, 0, 0, 0)));
	if (nk_begin(ctx, "kill_header", nk_rect(5, height*0.15f, width * 0.19f, 190),
		NK_WINDOW_NO_SCROLLBAR))
	{
		static const float kill_ratio[] = { 0.3f,0.3f, 0.4f };  /* 0.3 + 0.4 + 0.3 = 1 */
		string roundStr = "Round " + std::to_string(game->round_number);
		const char * round_char = roundStr.c_str();

		string goldStr = std::to_string(player->gold);
		string vicPtsStr = std::to_string(leaderBoard->currPoints[player->player_id]);
		const char * gold_char = goldStr.c_str();
		const char * vic_char = vicPtsStr.c_str();
		nk_style_set_font(ctx, &(media->font_48->handle));
		nk_layout_row_dynamic(ctx, 50, 1);
		nk_label(ctx, round_char, NK_TEXT_RIGHT | NK_TEXT_ALIGN_CENTERED);
		nk_style_set_font(ctx, &(glfw.atlas.default_font->handle));

		nk_layout_row(ctx, NK_DYNAMIC, 116, 3, kill_ratio);

		nk_spacing(ctx, 1);
		if (nk_group_begin(ctx, "icons", NK_WINDOW_NO_SCROLLBAR)) { // column 1
			nk_layout_row_static(ctx, 36, 36, 1);
			nk_image(ctx, media->gold);
			nk_layout_row_static(ctx, 20, 1, 1);
			nk_layout_row_static(ctx, 36, 36, 1);
			nk_image(ctx, media->points);
		}
		nk_group_end(ctx);

		if (nk_group_begin(ctx, "nums", NK_WINDOW_NO_SCROLLBAR)) { // column 1
			nk_layout_row_static(ctx, 36, 36, 1);
			nk_label(ctx, gold_char, NK_TEXT_RIGHT | NK_TEXT_ALIGN_CENTERED);
			nk_layout_row_static(ctx, 20, 1, 1);
			nk_layout_row_static(ctx, 36, 36, 1);
			nk_text(ctx, vic_char, strlen(vic_char), NK_TEXT_RIGHT | NK_TEXT_ALIGN_CENTERED);
		}
		nk_group_end(ctx);
	}
	nk_end(ctx);
	nk_style_pop_color(ctx);
	nk_style_pop_style_item(ctx);
}

static void 
ui_skill_group(struct nk_context *ctx, struct media *media, int width, int height, ScenePlayer * player,
	vector<int> prices, int row, char * name) {
	ArcheType type = player->modelType;
	static const float skratio[] = { 0.38f, 0.24f, 0.38f };  /* 0.3 + 0.4 + 0.3 = 1 */
	static const unsigned int sequential_bindings[] = {  OMNI_SKILL_INDEX, DIR_SKILL_INDEX, PROJ_INDEX, EVADE_INDEX };
	nk_layout_row_dynamic(ctx, height*0.23f + 160,1);

	if (nk_group_begin(ctx, name, NK_WINDOW_NO_SCROLLBAR)) {
		nk_layout_row(ctx, NK_DYNAMIC, height*0.22f +160, 3, skratio);
		for (int j = 0; j < 3; j++) {
			int i = j / 2 + row*2;
			if (j % 2 == 0) {
				Skill & skill = player->availableSkills[i];
				const char * skill_string = skill.skillName.c_str();
				string p = "Cost: " + to_string(prices[i]);
				const char * price = p.c_str();
				if (nk_group_begin(ctx, skill_string, NK_WINDOW_NO_SCROLLBAR)) { // column 1
					nk_layout_row_static(ctx, height*0.15, height*0.15, 1); // nested row
					if (type == WARRIOR) {
						nk_image(ctx, media->warrior_skills[sequential_bindings[i]]);
					}
					else if (type == MAGE) {
						nk_image(ctx, media->mage_skills[sequential_bindings[i]]);
					}
					else if (type == ASSASSIN) {
						nk_image(ctx, media->assassin_skills[sequential_bindings[i]]);
					}
					else {
						nk_image(ctx, media->king_skills[sequential_bindings[i]]);
					}
					nk_layout_row_dynamic(ctx, 32, 1);
					nk_label(ctx, skill_string, NK_TEXT_ALIGN_LEFT);
					nk_layout_row_dynamic(ctx, 32, 1);
					nk_label(ctx, "", NK_TEXT_ALIGN_LEFT);
					nk_layout_row_dynamic(ctx, 32, 1);
					nk_label(ctx, price, NK_TEXT_ALIGN_LEFT);
					nk_layout_row_dynamic(ctx, 32, 1);
					if (skill.level < 3) {
						string level = "Current Level: " + to_string(skill.level);
						nk_label(ctx, level.c_str(), NK_TEXT_ALIGN_LEFT);
					}
					else {
						nk_label(ctx, "MAX LEVEL", NK_TEXT_ALIGN_LEFT);
					}
					nk_layout_row_dynamic(ctx, 48, 1);
					if (skill.level < 3) {
						if (player->gold >= prices[i]) {
							if (nk_button_label(ctx, "upgrade")) {
								//Gold check and max level check
								player->gold -= prices[i];
								skill.level++;
								Window_static::playChaching();
							}
						}
						else {
							if (nk_button_label(ctx, "NOT ENOUGH GOLD")) {
								Window_static::playInvalidButtonPress();
							}
						}
					}
					else {
						if (nk_button_label(ctx, "NOT AVAILABLE")) {
							Window_static::playInvalidButtonPress();
						};
					}
					
				}
				nk_group_end(ctx);
			}
			else {
				nk_spacing(ctx, 1);
			}

		}
	}
	nk_group_end(ctx);
}


/*
	Scale cost of skill based on skill level.
*/
vector<int> scaleSkillCost(ScenePlayer* player)
{
	vector<int> prices;
	for (int i = 0; i < player->availableSkills.size(); i++)
	{
		// get current skill & ajdust gold based on level
		Skill curr_skill = player->availableSkills[i];	
		switch (curr_skill.level)
		{
			case 1: prices.push_back(10); break;
			case 2: prices.push_back(15); break;
			case 3: prices.push_back(20); break;
			default: prices.push_back(1000); break; // shouldn't happen
		}
	}

	return prices;
}

static void ui_skills_shop(struct nk_context *ctx, struct media *media, int width, int height, ScenePlayer * player, ClientGame * game) {
	char* skill_string[4] = { "Cone AOE", "AOE", "Evade", "Projectile" };
	vector<int> prices = scaleSkillCost(player);

	//ArcheType type = player->modelType;
	if (nk_group_begin(ctx, "skill", NK_WINDOW_NO_SCROLLBAR)) {
		ui_skill_group(ctx, media, width, height, player, prices, 0, "row 0");
		ui_skill_group(ctx, media, width, height, player, prices, 1, "row 1");
	}
	nk_group_end(ctx);
}

static void ui_bets_shop(struct nk_context *ctx, struct media *media, int width, int height, ScenePlayer * player, ClientGame * game, guiStatus & guiS) {
	char* skill_string[4] = { "Cone AOE", "AOE", "Evade", "Projectile" };
	static const char * characterTypeStrings[] = { "HUMAN", "MAGE", "ASSASSIN","WARRIOR","KING" };
	char* prices[4] = { "Cost: 5", "Cost: 10", "Cost: 15", "Cost: 20" };
	static const float bet_ratio[] = { 0.25f, 0.25f, 0.25f, 0.25f };
	static int op = -1;
	ArcheType type = player->modelType;
	if (nk_group_begin(ctx, "bets_shop", NK_WINDOW_NO_SCROLLBAR)) {
		nk_layout_row_static(ctx, height *0.12f, height *0.12f, 1); // nested row
		nk_layout_row(ctx, NK_DYNAMIC, width *0.13f +100, 4, bet_ratio);
		for (int i = 1; i < 5; i++) {
			//if (i == type) continue;
			if (nk_group_begin(ctx, characterTypeStrings[i], 0)) { // column 1
				nk_layout_row_static(ctx, width *0.12f, width *0.12f, 1); // nested row

				if (i == WARRIOR)
					nk_image(ctx, media->warrior);
				else if (i == MAGE)
					nk_image(ctx, media->mage);
				else if (i == ASSASSIN)
					nk_image(ctx, media->assasin);
				else
					nk_image(ctx, media->king);
				nk_layout_row_dynamic(ctx,70, 1);
				if (nk_option_label(ctx, characterTypeStrings[i], op == i)) op = static_cast<ArcheType>(i);

			}
			nk_group_end(ctx);
		}
		const char * amount;
		string s = "You are betting: " + std::to_string(guiS.betAmount) + " gold";
		amount = s.c_str();
		nk_layout_row_static(ctx, 48, 0.6*width, 1);
		nk_label(ctx, amount, NK_TEXT_CENTERED);
		nk_layout_row(ctx, NK_DYNAMIC, 65, 4, bet_ratio);
		nk_spacing(ctx, 1);
		nk_slider_int(ctx, 0, &guiS.betAmount, player->gold, 1);
		nk_spacing(ctx, 1);
		nk_layout_row(ctx, NK_DYNAMIC, height*0.05f, 4, bet_ratio);
		nk_spacing(ctx, 1);
		if (player->amount_invested > 0) {
			nk_label(ctx, "Bet placed", NK_TEXT_CENTERED);
		} else if (op >= 1 && guiS.betAmount > 0 && guiS.betAmount <= player->gold && nk_button_label(ctx, "Bet")) {
			Window_static::playInvest();
			player->amount_invested = guiS.betAmount;
			player->player_invested_in = static_cast<ArcheType>(op);
			player->gold -= guiS.betAmount;
			guiS.betAmount = 0;
		}
		nk_spacing(ctx, 1);
	
		}
		nk_group_end(ctx);
}

static void ui_cheat_shop(struct nk_context *ctx, struct media *media, int width, int height, ScenePlayer * player, ClientGame * game) {
	if (nk_group_begin(ctx, "cheat", NK_WINDOW_NO_SCROLLBAR)) {
		static const float cheatRatio[] = { 0.25f, 0.25f,  0.20f, 0.30f };
		static const float middeRatio[] = { 0.33f, 0.33f, 0.34f };
		nk_layout_row_static(ctx, 0.1*height, 0.3*width, 1);
		nk_layout_row(ctx, NK_DYNAMIC, 0.13*width, 4, cheatRatio);
		nk_spacing(ctx, 1);
		string cheating_point = to_string(CHEATING_POINTS) + " Point";
		nk_label(ctx, cheating_point.c_str(), NK_TEXT_CENTERED);
		nk_image(ctx, media->points);
		nk_spacing(ctx, 1);
		nk_layout_row(ctx, NK_DYNAMIC, height*0.03f, 3, middeRatio);
		nk_spacing(ctx, 1);
		string cheating_gold = "Cost: " + to_string(CHEATING_GOLD) + " gold";
		nk_label(ctx, cheating_gold.c_str(), NK_TEXT_CENTERED);
		nk_spacing(ctx, 1);
		nk_layout_row(ctx, NK_DYNAMIC, height*0.04f, 3, middeRatio);
		nk_spacing(ctx, 1);
		if (player->gold >= CHEATING_GOLD) {
			if (nk_button_label(ctx, "Buy Points!")) {
				game->cheatingPoints += CHEATING_POINTS;
				player->gold -= CHEATING_GOLD;
				Window_static::playChaching();
			}
		}
		else {
			if ((nk_button_label(ctx, "NOT ENOUGH GOLD"))) {
				Window_static::playInvalidButtonPress();
			}
		}
		nk_spacing(ctx, 1);

	}
	nk_group_end(ctx);
}

static void ui_shop(struct nk_context *ctx, struct media *media, int width, int height, ScenePlayer * player, ClientGame * game, guiStatus & gStatuses) {

	if (nk_begin(ctx, "Shop_phase", nk_rect(0, 0, width, height),
		NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND
	))
	{
		static const float ratio[] = { 0.35f, 0.3f, 0.35f };  /* 0.3 + 0.4 + 0.3 = 1 */


		static const float choice_ratio[] = { 0.20f, 0.15f, 0.65f };
		ctx->style.window.fixed_background = nk_style_item_color(nk_rgba(0, 0, 0, 0));
		ui_prepare_title(ctx, media, width, height, "Shop", game);

		nk_layout_row(ctx, NK_DYNAMIC, height*0.8, 3, choice_ratio);
		nk_spacing(ctx, 1);
		if (nk_group_begin(ctx, "shop_selections", NK_WINDOW_NO_SCROLLBAR)) { // column 1

			nk_layout_row_dynamic(ctx, 40, 1);
			if (nk_button_label(ctx, "Skills")) {
				Window_static::playButtonPress();
				gStatuses.shopCategory = 0;
			}
			nk_layout_row_static(ctx, 30, 1, 1);
			nk_layout_row_dynamic(ctx, 40, 1);
			if (nk_button_label(ctx, "Bet")) {
				Window_static::playButtonPress();
				gStatuses.shopCategory = 1;
			}
			nk_layout_row_static(ctx, 30, 1, 1);
			nk_layout_row_dynamic(ctx, 40, 1);
			if (nk_button_label(ctx, "Buy Points!")) {
				Window_static::playButtonPress();
				gStatuses.shopCategory = 2;
			}
		}
		nk_group_end(ctx);

		if (gStatuses.shopCategory == 0) {
			ui_skills_shop(ctx, media, width, height, player, game);
		}
		else if (gStatuses.shopCategory == 1) {
			ui_bets_shop(ctx, media, width, height, player, game, gStatuses);
		}
		else {
			ui_cheat_shop(ctx, media, width, height, player, game);
		}


	}
	nk_end(ctx);

	if (nk_begin(ctx, "SwitchPageBack", nk_rect(0.03*width, 0.9*height, height*0.1, height*0.1),
		NK_WINDOW_NO_SCROLLBAR)) {
		nk_layout_row_static(ctx, height*0.1, height*0.1, 1);
		if (nk_button_image(ctx, media->left_arrow)) {
			Window_static::playButtonPress();
			gStatuses.currPrepareLayout = 0;
		}
	}
	nk_end(ctx);
}

static void skillUpgrades(nk_context* ctx, media* art, ScenePlayer* player) {
	const auto prices = scaleSkillCost(player);
	const auto icons = skillIcons(art, player->modelType);
	nk_style_set_font(ctx, &art->font_22->handle);
	const float columns[] = {0.075f, 0.25f, 0.36f, 0.315f};
	for (int i = 0; i < 4; ++i) {
		auto& skill = player->availableSkills[skillOrder[i]];
		const int cost = prices[skillOrder[i]];
		nk_layout_row(ctx, NK_DYNAMIC, 60, 4, columns);
		const auto icon = nk_widget_bounds(ctx);
		auto* canvas = nk_window_get_canvas(ctx);
		const float side = MIN(icon.w, 48);
		nk_draw_image(canvas, nk_rect(icon.x+(icon.w-side)/2,icon.y+(icon.h-side)/2,side,side), &icons[i], highlightColor);
		nk_spacing(ctx, 1);
		const auto label = string(skillKeys[i]) + "   " + skillLabel(player->modelType, i);
		const auto name = nk_widget_bounds(ctx);
		nk_label(ctx, label.c_str(), NK_TEXT_LEFT);
		for (unsigned pip = 0; pip < 3; ++pip) {
			nk_fill_rect(canvas, nk_rect(name.x+2+pip*19,name.y+47,16,4), 0, pip < skill.level ? highlightColor : tileColor);
		}
		if (skill.level >= 3) {
			nk_spacing(ctx, 1);
			nk_label_colored(ctx, "Max level", NK_TEXT_CENTERED, highlightColor);
			continue;
		}
		const auto current = Skill::calculateSkillBasedOnLevel(skill, skill.level);
		const auto upgraded = Skill::calculateSkillBasedOnLevel(skill, skill.level + 1);
		const bool duration = current.duration != upgraded.duration;
		char benefit[48];
		sprintf(benefit, "%s %.1fs > %.1fs", duration ? "Duration" : "Cooldown",
			(duration ? current.duration : current.cooldown) / 1000.0,
			(duration ? upgraded.duration : upgraded.cooldown) / 1000.0);
		if (current.range != upgraded.range || current.speed != upgraded.speed) {
			if (nk_group_begin(ctx, label.c_str(), NK_WINDOW_NO_SCROLLBAR)) {
				nk_layout_row_dynamic(ctx, 22, 1);
				nk_label(ctx, benefit, NK_TEXT_CENTERED);
				string extra;
				if (current.range != upgraded.range) extra = "+" + to_string(int(upgraded.range - current.range)) + " range";
				if (current.speed != upgraded.speed) extra += extra.empty() ? "Faster shot" : " / faster";
				nk_label_colored(ctx, extra.c_str(), NK_TEXT_CENTERED, highlightColor);
				nk_group_end(ctx);
			}
		} else nk_label(ctx, benefit, NK_TEXT_CENTERED);
		if (player->gold < cost) {
			nk_label(ctx, ("Need " + to_string(cost-player->gold) + " more gold").c_str(), NK_TEXT_CENTERED);
		} else if (nk_button_label(ctx, ("Level " + to_string(skill.level + 1) + "  /  " + to_string(cost) + " gold").c_str())) {
			player->gold -= cost;
			++skill.level;
			Window_static::playChaching();
		}
	}
}

static void practiceResults(nk_context* ctx, media* art, int width, int height, ScenePlayer* player, LeaderBoard* board, ClientGame* game, guiStatus& status) {
	const int hits = board->currentKills[game->client_id];
	const bool shopping = status.currPrepareLayout == 1;
	const int w = MIN(shopping ? 880 : 760, width - 2*inset);
	const int h = shopping ? 496 : 300;
	nk_begin(ctx, "Practice backdrop", nk_rect(0,0,width,height), NK_WINDOW_BACKGROUND | NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR);
	nk_end(ctx);
	set_style(ctx, THEME_RED);
	ctx->style.window.fixed_background = nk_style_item_color(panelColor);
	if (nk_begin(ctx, "Practice results", nk_rect((width-w)/2, (height-h)/2, w, h), NK_WINDOW_NO_SCROLLBAR)) {
		nk_style_set_font(ctx, &art->font_48->handle);
		nk_layout_row_dynamic(ctx, 64, 1);
		const string title = shopping ? "Upgrades   |   Gold: " + to_string(player->gold) :
			(hits >= PRACTICE_GOAL ? "Goal complete!" : "Round complete");
		nk_label_colored(ctx, title.c_str(), NK_TEXT_CENTERED, highlightColor);
		if (shopping) skillUpgrades(ctx, art, player);
		nk_style_set_font(ctx, width >= 900 ? &art->font_32->handle : &art->font_22->handle);
		nk_layout_row_dynamic(ctx, 44, 1);
		if (!shopping) {
			const string score = "Hits: " + to_string(hits) + "   |   Goal: 3   |   Gold: " + to_string(player->gold);
			nk_label(ctx, score.c_str(), NK_TEXT_CENTERED);
			nk_style_set_font(ctx, &art->font_22->handle);
			nk_label(ctx, drillTips[game->round_number-1], NK_TEXT_CENTERED);
			nk_style_set_font(ctx, width >= 900 ? &art->font_32->handle : &art->font_22->handle);
		}
		const string next = "Next: " + string(drills[game->round_number-1]) + " in " + to_string(remainingSeconds(game->prepareTimer)) + "s";
		nk_label(ctx, next.c_str(), NK_TEXT_CENTERED);
		nk_layout_row_dynamic(ctx, 60, 2);
		auto shop = ctx->style.button;
		shop.normal = nk_style_item_color(tileColor);
		if (nk_button_label_styled(ctx, &shop, shopping ? "Results  [Tab]" : "Shop  [Tab]")) status.currPrepareLayout = !shopping;
		if (nk_button_label(ctx, "Next round  [Space]")) game->prepareTimer = nanoseconds::zero();
	}
	nk_end(ctx);
	nk_style_set_font(ctx, &glfw.atlas.default_font->handle);
	if (game->prepareTimer <= nanoseconds::zero()) game->switchPhase();
}

static const struct nk_image& portraitFor(const media* art, ArcheType type) {
	switch (type) {
	case MAGE: return art->mage;
	case ASSASSIN: return art->assasin;
	case WARRIOR: return art->warrior;
	default: return art->king;
	}
}

static bool shopTab(nk_context* ctx, const char* label, bool selected) {
	auto style = ctx->style.button;
	style.normal = nk_style_item_color(selected ? nk_rgb(77, 50, 43) : tileColor);
	style.hover = nk_style_item_color(nk_rgb(87, 68, 63));
	style.border_color = selected ? highlightColor : tileColor;
	style.border = selected ? 2 : 1;
	style.text_normal = selected ? highlightColor : textColor;
	return nk_button_label_styled(ctx, &style, label);
}

static void arenaResults(nk_context* ctx, media* art, ClientGame* game, const ScenePlayer* player,
	const vector<string>& names, const vector<ArcheType>& classes) {
	const auto& board = *game->leaderBoard;
	auto points = board.currPoints;
	points[game->client_id] += game->cheatingPoints;
	auto standings = points;
	std::sort(standings.begin(), standings.end(), std::greater<int>());
	int order[] = {0,1,2,3};
	std::stable_sort(std::begin(order), std::end(order), [&](int a, int b) {
		return board.currentKills[a] > board.currentKills[b];
	});
	const float columns[] = {.08f,.07f,.25f,.105f,.115f,.12f,.13f,.13f};
	nk_layout_row(ctx, NK_DYNAMIC, 30, 8, columns);
	for (const char* heading : {"Rank", "", "Fighter", "Kills", "Deaths", "Gold", "Points", "Overall"})
		nk_label_colored(ctx, heading, NK_TEXT_CENTERED, highlightColor);
	int rank = 1;
	for (int row = 0; row < ARENA_SIZE; ++row) {
		const int id = order[row];
		const bool self = id == game->client_id;
		if (row && board.currentKills[id] != board.currentKills[order[row-1]]) ++rank;
		const int overall = rankAt(standings, std::find(standings.begin(), standings.end(), points[id]) - standings.begin());
		nk_layout_row(ctx, NK_DYNAMIC, 54, 8, columns);
		const auto color = self ? highlightColor : textColor;
		nk_label_colored(ctx, to_string(rank).c_str(), NK_TEXT_CENTERED, color);
		nk_image(ctx, portraitFor(art, classes[id]));
		nk_label_colored(ctx, (self ? names[id] + " (you)" : names[id]).c_str(), NK_TEXT_CENTERED, color);
		for (int amount : {board.currentKills[id], board.currentDeaths[id], self ? player->gold : board.currGold[id], points[id], overall})
			nk_label_colored(ctx, to_string(amount).c_str(), NK_TEXT_CENTERED, color);
	}
}

static void arenaBet(nk_context* ctx, media* art, ScenePlayer* player, ClientGame* game,
	const vector<string>& names, const vector<ArcheType>& classes, guiStatus& status) {
	const bool placed = player->amount_invested > 0;
	nk_layout_row_dynamic(ctx, 30, 1);
	nk_label(ctx, "Most kills next round wins. Ties pay too.", NK_TEXT_CENTERED);
	nk_layout_row_dynamic(ctx, 112, 4);
	for (int i = MAGE; i <= KING; ++i) {
		const auto type = static_cast<ArcheType>(i);
		const auto id = std::find(classes.begin(), classes.end(), type) - classes.begin();
		const auto label = string(classNames[i-MAGE]) + " / " + names.at(id);
		auto style = ctx->style.button;
		const bool selected = (placed ? player->player_invested_in : status.betTarget) == type;
		style.normal = nk_style_item_color(selected ? nk_rgb(77, 50, 43) : tileColor);
		style.hover = placed ? style.normal : nk_style_item_color(nk_rgb(87, 68, 63));
		style.active = style.hover;
		style.border_color = selected ? highlightColor : tileColor;
		style.border = selected ? 3 : 1;
		style.text_alignment = NK_TEXT_ALIGN_CENTERED | NK_TEXT_ALIGN_BOTTOM;
		const auto box = nk_widget_bounds(ctx);
		if (nk_button_label_styled(ctx, &style, label.c_str()) && !placed) status.betTarget = type;
		nk_draw_image(nk_window_get_canvas(ctx), nk_rect(box.x+(box.w-64)/2, box.y+9,64,64), &portraitFor(art,type), textColor);
	}
	if (placed) {
		nk_layout_row_dynamic(ctx, 56, 1);
		const auto receipt = string(classNames[player->player_invested_in-MAGE]) + "   /   " +
			to_string(player->amount_invested) + " gold locked   /   " + to_string(2*player->amount_invested) + " if correct";
		nk_label_colored(ctx, receipt.c_str(), NK_TEXT_CENTERED, highlightColor);
		return;
	}
	if (!player->gold) {
		nk_layout_row_dynamic(ctx, 56, 1);
		nk_label(ctx, "No gold left to bet", NK_TEXT_CENTERED);
		return;
	}
	status.betAmount = std::min(status.betAmount, player->gold);
	const float slider[] = {.18f,.08f,.48f,.08f,.18f};
	nk_layout_row(ctx, NK_DYNAMIC, 42, 5, slider);
	nk_label(ctx, ("Bet: " + to_string(status.betAmount)).c_str(), NK_TEXT_CENTERED);
	if (shopTab(ctx, "-", false)) status.betAmount = std::max(0,status.betAmount-1);
	nk_slider_int(ctx, 0, &status.betAmount, player->gold, 1);
	if (shopTab(ctx, "+", false)) status.betAmount = std::min(player->gold,status.betAmount+1);
	nk_label_colored(ctx, ("Return: " + to_string(2*status.betAmount)).c_str(), NK_TEXT_CENTERED, highlightColor);
	const float confirm[] = {.25f,.50f,.25f};
	nk_layout_row(ctx, NK_DYNAMIC, 52, 3, confirm);
	nk_spacing(ctx, 1);
	if (status.betTarget == NONE || !status.betAmount) {
		nk_label(ctx, status.betTarget == NONE ? "Pick a fighter" : "Set your stake", NK_TEXT_CENTERED);
	} else {
		const auto label = "Bet " + to_string(status.betAmount) + " gold on " + classNames[status.betTarget-MAGE];
		if (nk_button_label(ctx, label.c_str())) {
			player->amount_invested = status.betAmount;
			player->player_invested_in = status.betTarget;
			player->gold -= status.betAmount;
			status.betAmount = 0;
			Window_static::playInvest();
		}
	}
}

static void arenaIntermission(nk_context* ctx, media* art, int width, int height, ScenePlayer* player,
	ClientGame* game, const vector<string>& names, const vector<ArcheType>& classes, guiStatus& status) {
	const int w = MIN(932, width-2*inset);
	const int h = MIN(552, height-2*inset);
	nk_begin(ctx, "Intermission backdrop", nk_rect(0,0,width,height), NK_WINDOW_BACKGROUND | NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR);
	nk_end(ctx);
	set_style(ctx, THEME_RED);
	ctx->style.window.fixed_background = nk_style_item_color(panelColor);
	ctx->style.window.padding = nk_vec2(18,14);
	ctx->style.window.border_color = nk_rgb(127, 100, 62);
	nk_style_set_font(ctx, &art->font_22->handle);
	if (nk_begin(ctx, "Intermission", nk_rect((width-w)/2,(height-h)/2,w,h), NK_WINDOW_BORDER | NK_WINDOW_NO_SCROLLBAR)) {
		const int seconds = remainingSeconds(game->prepareTimer);
		const float head[] = {.40f,.05f,.125f,.05f,.145f,.23f};
		nk_layout_row(ctx,NK_DYNAMIC,44,6,head);
		nk_style_set_font(ctx, &art->font_32->handle);
		nk_label(ctx, ("Round " + to_string(game->round_number-1) + " complete").c_str(), NK_TEXT_LEFT);
		nk_image(ctx, art->gold);
		nk_label_colored(ctx, to_string(player->gold).c_str(), NK_TEXT_LEFT, highlightColor);
		nk_image(ctx, art->points);
		nk_label(ctx, to_string(game->leaderBoard->currPoints[game->client_id]+game->cheatingPoints).c_str(), NK_TEXT_LEFT);
		nk_label_colored(ctx, ("0:" + string(seconds < 10 ? "0" : "") + to_string(seconds)).c_str(), NK_TEXT_RIGHT,
			seconds <= TIMER_COUNTDOWN ? highlightColor : textColor);
		nk_layout_row_dynamic(ctx,46,4);
		const char* tabs[] = {"Results","Skills","Bet","Points"};
		for (int i = 0; i < 4; ++i) {
			const bool active = i == (status.currPrepareLayout ? status.shopCategory+1 : 0);
			if (shopTab(ctx,tabs[i],active)) {
				status.currPrepareLayout = i ? 1 : 0;
				if (i) status.shopCategory = i-1;
				Window_static::playButtonPress();
			}
		}
		nk_style_set_font(ctx, &art->font_22->handle);
		nk_layout_row_dynamic(ctx,h-242,1);
		if (nk_group_begin(ctx, tabs[status.currPrepareLayout ? status.shopCategory+1 : 0], 0)) {
			if (!status.currPrepareLayout) arenaResults(ctx, art, game, player, names, classes);
			else if (status.shopCategory == 0) skillUpgrades(ctx,art,player);
			else if (status.shopCategory == 1) arenaBet(ctx,art,player,game,names,classes,status);
			else {
				nk_layout_row_dynamic(ctx,42,1);
				const string offer = to_string(CHEATING_POINTS) + " points  /  " + to_string(CHEATING_GOLD) + " gold";
				nk_label(ctx, offer.c_str(), NK_TEXT_CENTERED);
				const float center[] = {.3f,.4f,.3f};
				nk_layout_row(ctx, NK_DYNAMIC, 90, 3, center);
				nk_spacing(ctx,1);
				const auto bounds = nk_widget_bounds(ctx);
				nk_draw_image(nk_window_get_canvas(ctx), nk_rect(bounds.x+bounds.w/2-40,bounds.y,80,80), &art->points, textColor);
				nk_spacing(ctx,2);
				nk_layout_row(ctx,NK_DYNAMIC,54,3,center);
				nk_spacing(ctx,1);
				if (player->gold < CHEATING_GOLD) {
					nk_label(ctx, ("Need " + to_string(CHEATING_GOLD-player->gold) + " more gold").c_str(), NK_TEXT_CENTERED);
				} else if (nk_button_label(ctx, "Buy points")) {
					game->cheatingPoints += CHEATING_POINTS;
					player->gold -= CHEATING_GOLD;
					Window_static::playChaching();
				}
				nk_spacing(ctx,1);
				nk_layout_row_dynamic(ctx,38,1);
				nk_label_colored(ctx, ("Purchased: +" + to_string(game->cheatingPoints) + " points").c_str(), NK_TEXT_CENTERED, highlightColor);
			}
			nk_group_end(ctx);
		}
		nk_layout_row_dynamic(ctx,32,1);
		string note;
		if (!status.currPrepareLayout && game->previousStake > 0) {
			const auto id = std::find(classes.begin(), classes.end(), game->previousPick) - classes.begin();
			const auto& kills = game->leaderBoard->currentKills;
			const bool won = kills.at(id) == *std::max_element(kills.begin(),kills.end());
			note = string(classNames[game->previousPick-MAGE]) + (won ? " won   /   +" : " lost   /   -") +
				to_string(game->previousStake) + " gold net";
		} else if (player->amount_invested > 0) {
			note = "Bet locked: " + to_string(player->amount_invested) + " gold on " + classNames[player->player_invested_in-MAGE];
		} else if (!status.currPrepareLayout) note = "Kills set round rank. Points decide the match.";
		else if (status.shopCategory == 0) note = "Upgrades last for the match.";
		else if (status.shopCategory == 1) note = "One bet per round. A win returns twice your stake.";
		nk_label_colored(ctx,note.c_str(),NK_TEXT_CENTERED,highlightColor);
		const float footer[] = {.48f,.52f};
		nk_layout_row(ctx,NK_DYNAMIC,54,2,footer);
		nk_label(ctx, status.currPrepareLayout ? "Tab: results" : "Tab: shop", NK_TEXT_LEFT);
		if (nk_button_label(ctx, isLocalMatch() ? ("Start round " + to_string(game->round_number) + "  [Space]").c_str() : "Ready  [Space]"))
			game->prepareTimer = nanoseconds::zero();
	}
	nk_end(ctx);
	nk_style_set_font(ctx,&glfw.atlas.default_font->handle);
	if (game->prepareTimer <= nanoseconds::zero()) game->switchPhase();
}

static void
prepare_layout(struct nk_context *ctx, struct media *media, int width, int height, ScenePlayer * player, LeaderBoard* leaderBoard, vector<string> usernames, vector<ArcheType> archetypes, ClientGame * game, guiStatus & gStatuses) {
	
	set_style(ctx, THEME_BLACK);
	ctx->style.text.color = nk_rgba(235, 255, 235, 255);
	ctx->style.button.text_normal = nk_rgba(235, 255, 235, 255);
	ctx->style.window.fixed_background = nk_style_item_image(media->prepare_background);
	if (isPractice()) {
		practiceResults(ctx, media, width, height, player, leaderBoard, game, gStatuses);
	}
	else if (isArena()) {
		arenaIntermission(ctx, media, width, height, player, game, usernames, archetypes, gStatuses);
	}
	else if (gStatuses.currPrepareLayout == 0) {
		ui_round_results(ctx, media, leaderBoard, usernames, archetypes, width, height, game, gStatuses);
	}
	else {
		ui_shop_header(ctx, media, width, height,  player, leaderBoard, game);
		ui_shop(ctx, media, width, height, player, game, gStatuses);
	}
}