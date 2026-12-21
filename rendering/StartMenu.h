#pragma once

struct StartMenu {
	enum Page { Home, Multiplayer, Host, Join, Controls };
	Page page = Home;
	int selected = 0;
	bool confirm = false;
	bool focusAddress = false;
	bool quit = false;
	char hostAddress[64]{};
	char joinAddress[260]{};
	const char* error = nullptr;
	const char* mode = nullptr;

	bool addressPage() const { return page == Host || page == Join; }
	char* address() { return page == Host ? hostAddress : joinAddress; }

	void open(Page next, int row = 0) {
		if (next == Host && page != Host && !hostAddress[0])
			strcpy_s(hostAddress, suggestedHostAddress().c_str());
		page = next;
		selected = row;
		confirm = false;
		focusAddress = addressPage();
		error = nullptr;
		mode = nullptr;
	}

	void back() {
		if (addressPage()) open(Multiplayer, page == Host ? 0 : 1);
		else if (page == Home) quit = true;
		else open(Home, page == Controls ? 4 : 0);
	}

	void key(int key) {
		if (key == GLFW_KEY_ESCAPE) { back(); return; }
		if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) confirm = true;
		if (addressPage()) return;
		const int count = page == Home ? 6 : page == Multiplayer ? 3 : 1;
		if (key == GLFW_KEY_UP || key == GLFW_KEY_LEFT) selected = (selected+count-1)%count;
		if (key == GLFW_KEY_DOWN || key == GLFW_KEY_RIGHT || key == GLFW_KEY_TAB) selected = (selected+1)%count;
	}

	void draw(nk_context* ctx, media* art, int width, int height) {
		set_style(ctx, THEME_RED);
		ctx->style.window.fixed_background = nk_style_item_image(art->lobby_background);
		nk_begin(ctx, "Title", nk_rect(0,0,width,height), NK_WINDOW_NO_INPUT | NK_WINDOW_BACKGROUND | NK_WINDOW_NO_SCROLLBAR);
		nk_end(ctx);
		ctx->style.window.fixed_background = nk_style_item_color(panelColor);
		const bool compact = width < 680 || height < 660;
		const int w = MIN(width-2*inset, 690);
		const int h = MIN(height-2*inset, (compact ? 306 : 374) - (page == Multiplayer ? 48 : 0));
		const int top = MIN(height-h-inset, (height*1.34f-h)/2);
		const auto* title = compact ? &art->font_22->handle : &art->font_32->handle;
		const auto* body = compact ? &art->font_18->handle : &art->font_22->handle;
		const int row = compact ? 52 : 66;
		if (nk_begin(ctx, "Start menu", nk_rect((width-w)/2, top, w, h), NK_WINDOW_NO_SCROLLBAR)) {
			auto label = [&](const char* text, bool heading = false) {
				nk_style_set_font(ctx, heading ? title : body);
				nk_layout_row_dynamic(ctx, heading ? row*.72f : row*.48f, 1);
				nk_label_colored(ctx, text, NK_TEXT_CENTERED, heading ? highlightColor : textColor);
			};
			auto button = [&](int id, const char* text, const struct nk_image* icon = nullptr, const char* hint = nullptr) {
				auto style = ctx->style.button;
				const bool active = selected == id;
				if (!active) style.normal = nk_style_item_color(tileColor);
				style.border = active || nk_widget_is_hovered(ctx) ? 2 : 0;
				style.border_color = active ? highlightColor : textColor;
				style.text_alignment = NK_TEXT_CENTERED;
				const auto box = nk_widget_bounds(ctx);
				nk_style_set_font(ctx, icon ? title : body);
				const bool click = nk_button_label_styled(ctx, &style, icon ? "" : text);
				if (icon) {
					const float side = box.h-14;
					auto* canvas = nk_window_get_canvas(ctx);
					nk_draw_image(canvas, nk_rect(box.x+inset, box.y+7, side, side), icon, textColor);
					const auto clear = nk_rgba(0,0,0,0);
					const float x = box.x+side+2*inset;
					const float space = box.w-side-3*inset;
					nk_draw_text(canvas, nk_rect(x, box.y+4, space, title->height), text, nk_strlen(text), title, clear, textColor);
					nk_draw_text(canvas, nk_rect(x, box.y+title->height+3, space, body->height),
						hint, nk_strlen(hint), body, clear, active ? highlightColor : textColor);
				}
				return click || (active && confirm);
			};

			if (page == Home) {
				label("Choose a mode", true);
				nk_layout_row_dynamic(ctx, row, 1);
				if (button(0, "Local multiplayer", &art->warrior, "Host or join a LAN game")) open(Multiplayer);
				if (button(1, "Solo", &art->king, "Fight three AI rivals")) mode = "local";
				if (button(2, "Practice", &art->mage, "Train against a target")) mode = "practice";
				nk_layout_row_dynamic(ctx, row*.8f, 3);
				if (button(3, "Spectate")) mode = "spectate";
				if (button(4, "Controls")) open(Controls);
				if (button(5, "Quit")) quit = true;
				label(error ? error : "Arrows: move     Enter: select");
			} else if (page == Multiplayer) {
				label("Local multiplayer", true);
				nk_layout_row_dynamic(ctx, row, 1);
				if (button(0, "Host", &art->king, "Create a lobby on this PC")) open(Host);
				if (button(1, "Join", &art->warrior, "Use a friend's address")) open(Join);
				if (button(2, "Back  [Esc]")) back();
				label("Use the same LAN or private VPN.");
			} else if (page == Controls) {
				label("Controls", true);
				label("Right-click or arrows: move");
				label("S: stop    Q / W / E / R: skills");
				label("Left-click or Enter: cast");
				label("Esc: cancel aim    F1: help");
				label("Tab: scores or shop");
				label("Space: ready up");
				nk_layout_row_dynamic(ctx, row*.8f, 1);
				if (button(0, "Back  [Esc]")) back();
			} else {
				const bool hosting = page == Host;
				label(hosting ? "Host a game" : "Join a game", true);
				label(hosting ? "This PC's LAN or VPN IPv4 address" : "Lobby address from your host");
				nk_layout_row_dynamic(ctx, row*.8f, 1);
				if (focusAddress) nk_edit_focus(ctx, NK_EDIT_FIELD);
				focusAddress = false;
				ctx->style.edit.border = 2;
				ctx->style.edit.border_color = highlightColor;
				const string before = address();
				nk_edit_string_zero_terminated(ctx, NK_EDIT_FIELD, address(),
					hosting ? sizeof(hostAddress) : sizeof(joinAddress), nk_filter_ascii);
				if (before != address()) error = nullptr;
				label(error ? error : "Example: 192.168.1.20:6666");
				label(hosting ? "Keep the server console open." : "Default port: 6666");
				nk_layout_row_dynamic(ctx, row*.85f, 2);
				if (button(-1, "Back  [Esc]")) back();
				else if (button(0, hosting ? "Host  [Enter]" : "Join  [Enter]")) {
					string host, port;
					if (parseLobbyAddress(address(), host, port)) mode = hosting ? "host" : "join";
					else {
						error = !address()[0] ? (hosting ? "Enter this PC's IPv4 address." : "Enter the host's address.") :
							"Use an address like 192.168.1.20:6666.";
						focusAddress = true;
					}
				}
			}
		}
		nk_end(ctx);
		confirm = false;
	}
};
