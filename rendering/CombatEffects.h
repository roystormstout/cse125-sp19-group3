#pragma once

// All short-lived marks use the same two-pixel grid and stepped fade.
struct CombatEffects {
	nk_command_buffer* canvas;
	const glm::mat4& vp;
	int width, height;

	glm::vec2 project(Point world) const {
		const auto clip = vp * glm::vec4(world, 1);
		if (clip.w <= 0) return glm::vec2(-1000);
		return glm::vec2((1 + clip.x/clip.w)*width/2, (1 - clip.y/clip.w)*height/2);
	}

	void stroke(glm::vec2 a, glm::vec2 b, nk_color color, float weight = 2) const {
		a = glm::round(a * 0.5f) * 2.0f;
		b = glm::round(b * 0.5f) * 2.0f;
		nk_stroke_line(canvas, a.x, a.y, b.x, b.y, weight + 2, nk_rgba(15, 13, 27, color.a * 3 / 4));
		nk_stroke_line(canvas, a.x, a.y, b.x, b.y, weight, color);
	}

	static glm::vec2 radial(float angle) {
		return glm::vec2(cos(angle), sin(angle) * 0.68f);
	}

	void playerRing(Point position) const {
		// Draw the front edge above capes and weapons; the rear edge stays on the ground.
		for (int quadrant = 0; quadrant < 2; ++quadrant) {
			float arc[26];
			for (int i = 0; i <= 12; ++i) {
				const float angle = quadrant*glm::half_pi<float>() + .165f + i * (glm::half_pi<float>()-.33f)/12;
				const auto p = project(position + Point(cos(angle),0,sin(angle))*2.15f);
				arc[2*i] = p.x;
				arc[2*i+1] = p.y;
			}
			nk_stroke_polyline(canvas, arc, 13, 5, nk_rgba(18, 16, 26, 190));
			nk_stroke_polyline(canvas, arc, 13, 3, highlightColor);
		}
	}

	void warning(Point source, const ArenaTell& tell, ArcheType type, Point player) const {
		if (tell.slot < 0 || (tell.slot == 3 && type == MAGE)) return;
		const auto delta = tell.end - source;
		const float reach = glm::length(delta);
		if (reach < 0.1f) return;
		const auto coral = nk_rgba(255, int(98 + tell.progress*70), 78, 255);
		if ((tell.slot == 2 && type != KING) || (tell.slot == 3 && type == KING)) {
			if (glm::distance(source, player) > reach + 4) return;
			for (int i = 0; i < 16; ++i) {
				const float angle = i * glm::pi<float>() / 8;
				const Point ray(cos(angle),0,sin(angle));
				const Point edge = source + ray*reach;
				stroke(project(edge), project(edge - ray*(0.4f + tell.progress)), coral);
			}
			return;
		}
		Point dir = delta / reach;
		if (type == KING && tell.slot == 2) {
			const auto offset = player-source;
			dir = std::abs(offset.x) > std::abs(offset.z) ? Point(glm::sign(offset.x),0,0) : Point(0,0,glm::sign(offset.z));
		}
		const float along = glm::dot(player-source, dir);
		if (along < 0 || along > reach+3 || glm::length(player-source-dir*along) > 4.5f) return;
		const auto from = project(source);
		const auto to = project(source + dir*reach);
		stroke(from, to, nk_rgba(255, 91, 62, 210), 2);
		stroke(from, glm::mix(from, to, tell.progress), coral, tell.slot == 3 ? 5 : 3);
	}

	void movement(Point position, float remaining) const {
		if (remaining <= 0) return;
		const auto center = project(position);
		const float t = glm::clamp(remaining / .45f, 0.f, 1.f);
		const int alpha = int(255 * glm::smoothstep(0.f, .32f, t));
		const auto mint = nk_rgba(118, 247, 203, alpha);
		const float ripple = 9 + 15*(1-t);
		nk_stroke_circle(canvas, nk_rect(center.x-ripple, center.y-ripple*.68f, 2*ripple, 1.36f*ripple),
			2, nk_rgba(118,247,203,int(t*165)));
		for (int i = 0; i < 3; ++i) {
			const float a = glm::half_pi<float>() + i * glm::two_pi<float>()/3;
			const auto tip = center + radial(a)*(5 + 11*t*t);
			const auto back = tip + radial(a)*7.0f;
			const auto wing = radial(a+glm::half_pi<float>())*6.0f;
			stroke(back-wing, tip, mint, 3);
			stroke(back+wing, tip, mint, 3);
		}
		nk_fill_circle(canvas, nk_rect(center.x-2,center.y-2,4,4), mint);
	}

	void hit(Point position, float remaining) const {
		if (remaining <= 0) return;
		const auto center = project(position);
		for (int i = 0; i < 4; ++i) {
			const auto dir = radial((i + 0.5f) * glm::half_pi<float>());
			const auto edge = center + dir * (18 - remaining * 60);
			stroke(edge, edge + dir * 8.0f, nk_rgb(255, 241, 179));
		}
	}

	void aim(Point origin, Point target, float range, bool charge) const {
		const Point delta = target - origin;
		const float distance = glm::length(delta);
		if (distance < .01f) return;
		// Project both ends of the same ground ray used by the cast. A charge always
		// travels its full range; a projectile can continue beyond the cursor.
		const auto start = project(origin);
		const auto limit = project(origin + delta * (range / distance));
		const auto tip = charge || distance >= range ? limit : project(target);
		const float length = glm::distance(start, tip);
		if (length < 3.f) return;
		const auto forward = (tip-start)/length;
		const glm::vec2 side(-forward.y,forward.x);
		const float head = std::min(charge ? 24.f : 18.f, length*.48f);
		const auto base = tip - forward*head;
		const auto wing = side * (head*.57f);
		const auto shaft = start + forward*std::min(32.f,length*.28f);
		stroke(shaft, base, highlightColor, charge ? 5 : 3);
		if (!charge && distance < range) {
			const float extra = glm::distance(tip,limit);
			for (float i=12; i+6 < extra && i < width+height; i+=16)
				stroke(tip+forward*i, tip+forward*(i+6), nk_rgba(255,215,112,145), 2);
		}
		for (float sign : {-1.f, 1.f}) {
			const auto tail = base + wing*sign;
			stroke(tail, tip, highlightColor, 4);
			stroke(tail, base - forward*2.f, highlightColor, 2);
		}
		nk_fill_triangle(canvas, tip.x, tip.y, base.x-wing.x, base.y-wing.y,
			base.x+wing.x, base.y+wing.y, highlightColor);
		if (glm::distance(tip,limit) > head)
			stroke(limit-side*5.f, limit+side*5.f, highlightColor);
	}

	void impact(Point position, float remaining) const {
		if (remaining <= 0) return;
		const auto origin = project(position);
		const int alpha = remaining > 0.12f ? 230 : 110;
		for (int i = 0; i < 7; ++i) {
			const float a = i * glm::two_pi<float>() / 7;
			const Point dir(cos(a), 0, sin(a));
			const auto tip = project(position + dir * (METEOR_RADIUS * (i%2 ? 0.92f : 0.66f)));
			const auto bend = glm::mix(origin, tip, 0.55f) + radial(a+1.57f)*6.0f;
			stroke(origin, bend, nk_rgba(255, 219, 115, alpha), 3);
			stroke(bend, tip, nk_rgba(249, 102, 57, alpha));
		}
	}

	void silence(Point origin, float progress) const {
		const auto top = project(origin + Point(0, 7, 0)) - glm::vec2(0, 6*progress);
		const int alpha = int(208 * (1-glm::smoothstep(.4f,1.f,progress)));
		const auto gold = nk_rgba(255, 214, 99, alpha);
		const float scale = glm::clamp(height/1300.f, .55f, .9f);
		const glm::vec2 crown[] = {{-23,-8},{-12,2},{0,-16},{12,2},{23,-8},{18,11},{-18,11},{-23,-8}};
		for (int i = 1; i < 8; ++i) stroke(top+crown[i-1]*scale, top+crown[i]*scale, gold, 2);
	}

	void cast(ArcheType type, int skill, Point origin, Point actor, float age) const {
		if (age < 0 || age >= 0.26f || skill < 0) return;
		const float t = floorf(age * 32) / 8;
		const float scale = glm::clamp(height / 900.0f, 0.65f, 1.4f);
		const int alpha = t < 0.5f ? 235 : 130;
		const auto center = project(origin);
		const auto feet = project(actor);
		const float radius = (16 + 46*t) * scale;
		if (skill == 33) return; // Silence has a longer, independent pulse.
		if (skill == 1 || skill == 11) {
			// A basic shot should not look like the class's area attack.
			const auto flash = skill == 11 ? nk_rgba(193, 155, 255, alpha) : nk_rgba(255, 184, 94, alpha);
			for (int i = 0; i < 4; ++i) {
				const auto ray = radial((i+.5f)*glm::half_pi<float>());
				stroke(center + ray*(8+14*t), center + ray*(13+14*t), flash);
			}
		} else if (skill == 0) {
			for (int side : {-1, 1}) {
				const auto base = feet + glm::vec2(side*(15 + 12*t), -20);
				stroke(base, base + glm::vec2(4, -16), nk_rgba(146, 234, 255, alpha));
			}
		} else if (type == MAGE) {
			for (int i = 0; i < 8; ++i) {
				const auto dir = radial(i * glm::quarter_pi<float>());
				const auto p = center + dir * radius - glm::vec2(0, (i%3)*9*t);
				stroke(p, p - dir * 7.0f, nk_rgba(255, 144, 66, alpha), 3);
			}
		} else if (type == ASSASSIN && skill == 13) {
			for (int i = -1; i <= 1; ++i) {
				const auto offset = glm::vec2(0,7*i-8);
				const auto trail = glm::length(feet-center) > 3 ? center : feet - glm::vec2(12,0);
				stroke(trail+offset, feet+offset, nk_rgba(186,151,255,alpha));
			}
		} else if (type == ASSASSIN) {
			for (int i = -1; i <= 1; ++i) {
				const auto p = glm::mix(center, feet, 0.4f) + glm::vec2(i*10 - 18 + 18*t, -8);
				stroke(p, p + glm::vec2(25, -42), nk_rgba(189, 137, 255, alpha));
			}
		} else if (type == WARRIOR && skill == 23) {
			for (int i = 1; i <= 6; ++i) {
				const auto p = glm::mix(feet, center, i/7.0f) + glm::vec2((i%2 ? 1 : -1)*radius*0.25f, -t*i);
				nk_fill_rect(canvas, nk_rect(p.x, p.y, 7, 5), 0, nk_rgba(198, 174, 149, alpha));
			}
		} else if (type == WARRIOR) {
			for (int i = 0; i < 8; ++i) {
				const float angle = t * 4 + i * 0.33f;
				stroke(center + radial(angle)*radius, center + radial(angle+0.33f)*radius,
					nk_rgba(187, 221, 242, alpha), 2 + i/2);
			}
		} else {
			for (int i = 0; i < 4; ++i) {
				const auto dir = radial(i * glm::half_pi<float>());
				stroke(center + dir * 13.0f, center + dir * radius, nk_rgba(255, 207, 91, alpha), 4);
			}
		}
	}
};
