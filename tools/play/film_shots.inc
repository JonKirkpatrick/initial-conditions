// The shots film.cpp can take. Each runs in a program of its own, and its name is that of its clip.

// ---- More helpers ----
const vec2 tower(13691.4f, 6907.1f);
auto ease = [](float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3 - 2 * x); };
auto friendAt = [&](int kind, vec2 p, vec2 facing) {
    const auto e = c->m_characters->add(kind, c->m_figures->kinds().at(kind).radius, sf::Vector3f(p.x, H(p.x, p.y), p.y), facing);
    auto* k = new CharacterControl; k->settings = c->m_figures->kinds().at(kind).moves; k->reset(facing);
    filmFriends.push_back({ e, k, std::nullopt });
};
// A camera at an offset (ahead, aside, up) from something that moves, a little lazy
auto follow = [&](std::function<vec3()> where, std::function<vec2()> way, std::function<vec3(float)> offset, float aim, float fov, float lazy = .12f) {
    auto p = std::make_shared<vec3>(where());
    auto w = std::make_shared<vec2>(way());
    cam([=] {
        *p += (where() - *p) * lazy;
        *w = glm::normalize(*w + (way() - *w) * .04f);
        const vec3 o = offset(float(filmT));
        vec3 eye = *p + vec3(w->x * o.x - w->y * o.y, o.z, w->y * o.x + w->x * o.y);
        eye.y = std::max(eye.y, std::max(H(eye.x, eye.z), sea) + .35f);
        return std::pair(eye, *p + vec3(0, aim, 0));
    }, fov);
};
auto ownWay = [&] { return c->m_played->m_characterControl.heading(); };
auto open = [&](vec2 p, float r) { bool prop = false;
    for (float x = -r; x <= r; x += 2.5f) for (float z = -r; z <= r; z += 2.5f)
        c->m_collision.forEachPropContact({p.x + x, H(p.x + x, p.y + z) + .5f, p.y + z}, 1.4f, [&](const vec3&, float, float) { prop = true; });
    return !prop; };
// Open and level ground near a place, looking spirally
auto level = [&](vec2 from, float r, float slope = .06f) {
    for (int i = 0; i < 4000; ++i) {
        const float d = 4 * std::sqrt(float(i)), al = i * 2.39996f;
        const vec2 p = from + d * vec2(std::cos(al), std::sin(al));
        if (H(p.x, p.y) < sea + 1.5f || c->m_wildPlants->m_growth->woodsAt(p) > .3f) continue;
        float worst = 0; for (int k = 0; k < 8; ++k) { vec2 q = p + turn({r, 0}, k * 45); worst = std::max(worst, std::abs(H(q.x, q.y) - H(p.x, p.y))); }
        if (worst < slope * r && open(p, r)) return p;
    }
    printf("nothing level\n"); return from;
};

// Sunlit and open ground near a place: something goes along a heading for a while, filmed from its side. Returns where it is halfway
auto stage = [&](vec2 from, vec2 way, vec2 toCamera, float half, float far) {
    const vec2 sun = sunWay(); vec2 best = from; float least = 1e9f;
    std::vector<vec2> trees, plants, rocks;
    auto gather = [&](auto& cells, auto& to) { for (auto& [k, cell] : cells) for (auto& r : cell.plants) { auto q = r.instance.positionAndScale; to.push_back({q.x, q.z}); } };
    gather(c->m_wildPlants->m_trees, trees), gather(c->m_wildPlants->m_plants, plants), gather(c->m_wildPlants->m_rocks, rocks);
    auto within = [&](const std::vector<vec2>& all, vec2 p, vec2 dir, float a, float b, float wide) { int k = 0; const vec2 x(-dir.y, dir.x);
        for (auto& q : all) { const vec2 d = q - p; const float al = glm::dot(d, dir); k += al > a && al < b && std::abs(glm::dot(d, x)) < wide; } return k; };
    for (int i = 0; i < 2500; ++i) {
        const float d = 4 * std::sqrt(float(i)), al = i * 2.39996f; const vec2 p = from + d * vec2(std::cos(al), std::sin(al));
        if (H(p.x, p.y) < sea + 1.5f) continue;
        float cost = d * .02f; bool ok = true;
        for (float m = -half; m <= half && ok; m += 3) { const vec2 q = p + way * m; ok = H(q.x, q.y) > sea + 1 && std::abs(H(q.x, q.y) - H(p.x, p.y)) < 1 + std::abs(m) * .12f && c->m_land->toRoad(q.x, q.y) > 3 && c->m_land->toRibbon(q.x, q.y) > 3; cost += std::abs(H(q.x, q.y) - H(p.x, p.y)) * .3f; }
        if (!ok) continue;
        cost += 9.f * within(trees, p, way, -half - 2, half + 2, 3) + 9.f * within(rocks, p, way, -half - 2, half + 2, 2.5f);
        for (float m = -half; m <= half; m += half / 2) cost += 4.f * within(trees, p + way * m, sun, -1, 32, 5) + 5.f * within(trees, p + way * m, toCamera, 0, far + 2, 3) + 5.f * within(rocks, p + way * m, toCamera, 0, far + 2, 2);
        cost += .6f * within(plants, p, toCamera, far * .4f, far + 1, half);
        if (cost < least) least = cost, best = p;
    }
    printf("stage %.0f %.0f cost %.1f\n", best.x, best.y, least); return best;
};
auto depth = [&](vec2 p) { return sea - H(p.x, p.y); };
// Open water near a place, and the way along it
auto water = [&](vec2 from, float deep) {
    for (int i = 0; i < 40000; ++i) { const float r = 3.f * std::sqrt(float(i)), a = i * 2.39996f; const vec2 p = from + r * vec2(std::cos(a), std::sin(a));
        if (depth(p) < deep) continue;
        for (int k = 0; k < 16; ++k) { const vec2 w(std::cos(k * .3927f), std::sin(k * .3927f)); bool ok = true; for (float m = -10; m < 90 && ok; m += 6) ok = depth(p + w * m) > deep && depth(p + w * m + vec2(-w.y, w.x) * 9.f) > deep * .6f && depth(p + w * m - vec2(-w.y, w.x) * 9.f) > deep * .6f;
            if (ok) { printf("water %.0f %.0f way %.2f %.2f\n", p.x, p.y, w.x, w.y); return std::pair(p, w); } } }
    printf("no water\n"); return std::pair(from, vec2(1, 0));
};
c->m_headlightState = Scene_IC_Camp::HeadlightState::Off;

shots.push_back({"harbour", [&] {
    go(11874, 8309); when(2026, 8, 4, 7.4); air(2.5f, .4f);
    vec3 p = plant("Bulrushes", {11874, 8309}, 90, 3);
    vec2 to = glm::normalize(vec2(11480, 8640) - vec2(p.x, p.z)), s(-to.y, to.x);
    cam([=] { const float k = ease(filmT / 7) ; vec2 q = vec2(p.x, p.z) - to * (9.f - 5 * k) + s * (-2.f + 3 * k); vec3 e = onGround(q, 1.5f + 2.2f * k);
        return std::pair(e, e + vec3(to.x, .02f - .05f * k, to.y)); }, 52);
    g.wait(1); g.record("harbour", 7);
}});

shots.push_back({"choose", [&] {
    { std::ifstream f("open_world.txt"); std::ofstream t("choose_world.txt"); for (std::string l; std::getline(f, l);) t << l << "\n"; t << "Character choose\n"; }
    photoCamera = nullptr;
    g.changeScene("CAMP", std::make_shared<Scene_IC_Camp>(g, "choose_world.txt"), false, true);
    auto k = std::dynamic_pointer_cast<Scene_IC_Camp>(g.currentScene());
    g.camp = k; k->m_gameTimeOfDay = 9; k->m_weather.changesByItself = false; k->m_windSpeed = 2; k->m_cloudCover = .3f;
    g.settle(k->m_homeLocationXZ.x, k->m_homeLocationXZ.y);
    int at = 0;
    g.record("choose", 6.4f, [&, k](float t) { const int want = int(t / 1.6f); if (want > at && at < 3) ++at, k->m_select->step(1); });
}});

shots.push_back({"roll", [&] {
    go(barrens.x, barrens.y); when(2026, 8, 4, 16.5); air(3, .3f);
    vec2 best = barrens, down(0, 1); float most = -9;
    for (float x = -500; x <= 500; x += 14) for (float z = -500; z <= 500; z += 14) {
        const vec2 p = barrens + vec2(x, z); const auto nn = c->normalAt(p.x, p.y); vec2 d(nn.x, nn.z);
        if (glm::length(d) < .1f || c->m_wildPlants->m_growth->woodsAt(p) > .3f) continue;
        d = glm::normalize(d); bool ok = true; float low = H(p.x, p.y), fall = low;
        for (float m = 4; m <= 64 && ok; m += 4) { const vec2 q = p + d * m; const float h = H(q.x, q.y); ok = h < low + .1f && h > sea + 1 && c->m_wildPlants->m_growth->woodsAt(q) < .4f; low = h; }
        if (!ok) continue; int hits = 0;
        for (float m = 0; m <= 64; m += 1.5f) { const vec2 q = p + d * m; c->m_collision.forEachPropContact({q.x, H(q.x, q.y) + .5f, q.y}, 1.2f, [&](const vec3&, float, float) { ++hits; }); }
        const float score = std::min((fall - low) / 64, .32f) - hits * .03f;
        if (score > most) most = score, best = p, down = d;
    }
    printf("hill %.0f %.0f %.2f\n", best.x, best.y, most);
    go(best.x, best.y); become(0, best, down);
    follow(here, [=] { return down; }, [](float t) { return vec3(4.4f - t * .4f, 2.4f, 1.3f); }, .1f, 44, .45f);
    in.forward = true; g.wait(.4f);
    g.record("roll", 5, [&](float t) { in.special = t > .8f; });
}});

shots.push_back({"spring", [&] {
    go(11874, 8309); const vec2 p = level({11874, 8309}, 7);
    go(p.x, p.y); when(2026, 8, 4, 9.5); air(2.5f, .35f);
    const vec2 w = turn(sunWay(), 40); become(1, p, w);
    const vec3 at = here();
    cam([=] { const vec3 q = here(); const vec2 v = turn(w, 14 - 6 * float(filmT)); return std::pair(at + vec3(v.x * 6.4f, .1f, v.y * 5.4f), vec3(at.x + (q.x - at.x) * .6f, at.y + .9f + (q.y - at.y) * .55f, at.z + (q.z - at.z) * .6f)); }, 52);
    g.record("spring", 5.4f, [&](float t) { in.special = t > .3f; });
}});

shots.push_back({"glide", [&] {
    go(tower.x, tower.y); when(2026, 8, 4, 16.5); air(3, .12f);
    vec2 best(0, -1); float most = -1e9f;
    for (int i = 0; i < 24; ++i) { const vec2 w = turn({0, -1}, i * 15); float s = 0; for (float m = 20; m < 140; m += 10) s += H(tower.x, tower.y) - std::max(H(tower.x + w.x * m, tower.y + w.y * m), sea); s += 500 * glm::dot(w, sunWay()); if (s > most) most = s, best = w; }
    const vec2 p = tower + best * 16.f; become(2, p, best, 1);
    auto& b = self(); b.position = b.previous = glm::dvec3(p.x, H(tower.x, tower.y) + 13, p.y); b.velocity = vec3(best.x, 0, best.y) * 9.f;
    in.forward = in.special = true;
    follow(here, [=] { return best; }, [](float t) { return vec3(4.4f - .2f * t, -2.6f + 1.f * t, .5f + .1f * t); }, .1f, 54, .3f);
    g.wait(.7f); g.record("glide", 5);
}});

// Animals: some of a kind go across the picture
auto parade = [&](const char* shotName, const char* kind, int count, float seconds, bool flees, float hour, float apart, float fov, float high, float far) {
    go(9900, 9300); when(2026, 8, 4, hour); air(3, .3f);
    const vec2 look = turn(sunWay(), 180 + 25); const vec2 p = stage({9900, 9300}, vec2(-look.y, look.x), -look, flees ? 16.f : 5.f, far);
    go(p.x, p.y);
    auto& A = *c->m_animals; const auto& k = *std::ranges::find_if(A.kinds(), [&](auto& q) { return q.name == kind; });
    const vec2 w = turn(sunWay(), 180 + 25), side(-w.y, w.x); // Ahead of the camera
    const vec2 eye = p - w * far;
    me.pos = {eye.x, H(eye.x, eye.y), eye.y};
    for (int i = 0; i < count; ++i) {
        const vec2 q = p - side * (flees ? 5.f + i * apart : 1.5f + i * apart) + w * (std::sin(i * 2.4f) * apart * .9f);
        A.m_residents.push_back({}); auto& r = A.m_residents.back(); r.kind = int(&k - A.kinds().data());
        r.animal = A.make(k, q, side, i + 1);
        r.animal->habits.notices = 0; r.animal->habits.scares = 0;
    }
    auto push = [&, side, w](float) { int i = 0; for (auto& r : A.all()) { auto& q = *r.animal; ++i;
        if (flees) { q.habits.scares = q.habits.safe = 1e6f; q.m_dodgeTime = 9; vec2 away = Heading::flat(q.position()) - vec2(me.pos.x, me.pos.z);
            q.m_dodge = std::remainder(std::atan2(-away.x, -away.y) - std::atan2(-side.x, -side.y), 6.2831853f); }
        else if (q.doing() != Animal::Doing::Going) q.goTo(Heading::flat(q.position()) + side * 30.f); } };
    const float size = k.height();
    cam([=] { const float t = filmT; const vec2 e = eye + side * (t * .5f); return std::pair(onGround(e, high), onGround(p + side * ((flees ? 1.f : .5f) * t), size * .55f)); }, fov);
    push(0); g.record(shotName, seconds, push);
};
shots.push_back({"caribou", [&] { parade("caribou", "Caribou", 7, 3.4f, true, 9, 2.6f, 42, 1.7f, 11); }});
shots.push_back({"bear", [&] { parade("bear", "Bear", 1, 3, false, 16.5, 3, 38, .8f, 6); }});
shots.push_back({"fox", [&] { parade("fox", "Fox", 2, 2.6f, false, 9, 1.8f, 32, .8f, 4); }});
shots.push_back({"puffins", [&] {
    const vec2 p = level({11874, 8309}, 6); go(p.x, p.y); when(2026, 8, 4, 9); air(3, .3f);
    auto& A = *c->m_animals; const auto& k = *std::ranges::find_if(A.kinds(), [&](auto& q) { return q.name == "Puffin"; });
    const vec2 w = turn(sunWay(), 180 + 25), side(-w.y, w.x); const vec2 eye = p - w * 2.6f; me.pos = {eye.x, H(eye.x, eye.y), eye.y};
    for (int i = 0; i < 7; ++i) { const vec2 q = p + side * ((i - 3) * .62f) + w * (.5f * (i % 3)); A.m_residents.push_back({}); auto& r = A.m_residents.back();
        r.kind = int(&k - A.kinds().data()); r.animal = A.make(k, q, turn(-w, i * 47 % 90 - 45), i + 1); r.animal->habits.scares = 0; r.animal->habits.notices = 30; }
    cam([=] { return std::pair(onGround(eye + side * float(.12f * filmT), .5f), onGround(p, .3f + .45f * ease((filmT - 2.2f) / 1.5f))); }, 44);
    g.record("puffins", 4, [&](float t) { int i = 0; for (auto& r : A.all()) { auto& b = static_cast<Bird&>(*r.animal); if (t > 2 + .13f * i++ && !b.isAirborne() && t < 3.6f && b.m_flight == Bird::Flight{}) b.takeOff(); } });
}});

shots.push_back({"pine", [&] {
    go(9560, 9420); when(2026, 8, 4, 9.5); air(2, .3f);
    vec3 t = tree("OldPine", {9560, 9420}, 700); go(t.x + 5, t.z);
    const vec2 s = sunWay(); become(1, vec2(t.x, t.z) + turn(s, 40) * 2.6f, turn(s, 50));
    cam([=] { const float k = filmT / 4; const vec2 w = turn(s, 60 - 25 * k); return std::pair(onGround(vec2(t.x, t.z) + w * 12.f, .9f + 1.5f * k), t + vec3(0, 1.5f + 8 * ease(k), 0)); }, 66);
    g.record("pine", 4);
}});

shots.push_back({"buggy", [&] {
    go(9900, 9300); when(2026, 8, 4, 16.6); air(3, .12f);
    const vec2 h = turn(sunWay(), -50), x(-h.y, h.x); const vec2 p = stage({9900, 9300}, h, x, 30, 5); go(p.x, p.y);
    auto& v = ride("Buggy", p - h * 24.f, h, 2); in.forward = in.sprint = true; g.wait(1);
    follow([&] { return v.position(); }, [&] { return v.heading(); }, [](float t) { return vec3(6.f - 2.f * t, 3.8f, 1.5f + .12f * t); }, .8f, 52, .3f);
    g.record("buggy", 4.4f, [&](float t) { in.left = t > 1.2f && t < 1.7f; in.right = t > 2.f && t < 2.9f; });
}});

shots.push_back({"walker", [&] {
    go(barrens.x, barrens.y); when(2026, 8, 4, 16.4); air(3, .25f);
    const vec2 h = turn(sunWay(), 40), x(-h.y, h.x); const vec2 p = stage(barrens, h, -x, 11, 5); go(p.x, p.y);
    auto& v = ride("Walker", p - h * 10.f, h, 0); in.forward = true; g.wait(1.2f);
    follow([&] { return v.position(); }, [&] { return v.heading(); }, [](float t) { return vec3(5.6f - .7f * t, -3.4f + .3f * t, 1.1f); }, 1.5f, 48, .2f);
    g.record("walker", 3.6f);
}});

shots.push_back({"boat", [&] {
    go(11530, 8700); when(2026, 8, 4, 16.8); air(4, .25f);
    const auto [p, way] = water({11530, 8700}, 3.5f); go(p.x, p.y);
    auto& v = ride("Watercraft", {11862, 8291}, way, 1); static_cast<Watercraft&>(v).m_position = glm::dvec3(p.x, sea, p.y);
    in.forward = in.sprint = true; g.wait(2);
    const float side = glm::dot(sunWay(), vec2(-way.y, way.x)) > 0 ? 1 : -1;
    follow([&] { return v.position(); }, [&] { return v.heading(); }, [=](float t) { return vec3(6.5f - 1.8f * t, side * 4.2f, 1.2f); }, .6f, 48, .35f);
    g.record("boat", 4, [&](float t) { in.right = t > 1.2f && t < 2.2f; in.left = t > 2.5f; });
}});

shots.push_back({"dive", [&] {
    go(11530, 8700); when(2026, 8, 4, 12); air(2, .15f);
    const auto [p, way] = water({11530, 8700}, 6.f); go(p.x, p.y);
    auto& v = ride("Watercraft", {11862, 8291}, way, 1); static_cast<Watercraft&>(v).m_position = glm::dvec3(p.x, sea, p.y);
    c->m_headlightState = Scene_IC_Camp::HeadlightState::On; in.forward = in.crouch = true; g.wait(2.6f);
    cam([&, q = &v] { vec2 h = q->heading(), x(-h.y, h.x); vec3 at = q->position(); vec3 e = at + vec3(h.x * (3.6f - .5f * float(filmT)) + x.x * 2.6f, .5f, h.y * (3.6f - .5f * float(filmT)) + x.y * 2.6f); e.y = std::min(std::max(e.y, H(e.x, e.z) + .3f), sea - .5f); return std::pair(e, at + vec3(0, .6f, 0)); }, 58);
    g.record("dive", 3.4f);
    printf("depth %.1f of %.1f\n", v.depth(), depth(vec2(v.position().x, v.position().z)));
}});

shots.push_back({"plane", [&] {
    // Round Cabot Tower
    go(tower.x, tower.y); when(2026, 8, 4, 16.8); air(3, .25f);
    const vec2 w = turn(sunWay(), 75), s(-w.y, w.x); const vec2 past = tower + (glm::dot(s, sunWay()) > 0 ? s : -s) * 24.f;
    auto& v = fly(past - w * 60.f, 26, w, 0); v.m_centre.y = H(tower.x, tower.y) + 13;
    g.wait(.3f);
    follow([&] { return v.position(); }, [=] { return w; }, [=](float t) { const float k = glm::dot(sunWay(), s) > 0 ? 1 : -1; return vec3(6.f - 2.4f * t, k * 7.f, 1.8f); }, .9f, 56, .5f);
    g.record("plane", 5);
}});

shots.push_back({"sunset", [&] {
    go(11530, 8700); when(2026, 8, 4, 18.75); air(3, .4f);
    const auto o = water({11530, 8700}, 3.5f).first; go(o.x, o.y);
    vec2 s = sunWay(), w = turn(s, 70); auto& v = fly(o + s * 40.f - w * 45.f, 9, w, 2); g.wait(.6f);
    follow([&] { return v.position(); }, [=] { return s; }, [](float t) { return vec3(-10 + .5f * t, -3 + 1.3f * t, -.9f); }, .6f, 56, .5f);
    g.record("sunset", 4.6f);
}});

shots.push_back({"eclipse", [&] {
    go(11874, 8309); c->m_latitude = 48.95f; c->m_longitude = -54.6f; double best = 16; float least = 9;
    for (double h = 15.5; h < 17; h += .003) { when(2024, 4, 8, h); if (c->m_astroState.eclipse.sunVisible < least) least = c->m_astroState.eclipse.sunVisible, best = h; }
    air(2, .1f); when(2024, 4, 8, best); auto q = c->m_astroState.sunDirection; const vec3 s(q.x, q.y, q.z), e = [&] { const auto o = water({11530, 8700}, 3.f).first; go(o.x, o.y); when(2024, 4, 8, best); return vec3(o.x, sea + 2.2f, o.y); }();
    cam([=] { return std::pair(e, e + vec3(s.x, s.y * .66f, s.z)); }, 50);
    g.wait(.5f); g.record("eclipse", 4.6f, [&](float t) { when(2024, 4, 8, best + (t - 2.5) * .0135); });
}});

shots.push_back({"dusk", [&] {
    go(11874, 8309); air(9, .4f); when(2026, 8, 4, 18.2); const vec2 s = turn(sunWay(), -8); vec2 p = {11862, 8310};
    cam([=] { vec3 e = onGround(p, 2.6f); return std::pair(e, e + vec3(s.x, .13f, s.y)); }, 62);
    g.wait(1); g.record("dusk", 5, [&](float t) { when(2026, 8, 4, 18.2 + 2.6 * t / 5); });
}});

shots.push_back({"fire", [&] {
    go(11874, 8309); when(2026, 8, 4, 20.35); air(1.6f, .25f);
    g.wait(4); const vec3 f = c->m_firesAndFireflies->fires().at(0).ground(); const vec2 o(f.x, f.z);
    auto ring = [&](float d) { return turn({0, -1}, d); };
    friendAt(1, o + ring(-62) * 1.9f, -ring(-62)); friendAt(2, o + ring(58) * 1.9f, -ring(58)); become(0, o + ring(0) * 1.9f, -ring(0));
    g.wait(2);
    cam([=] { const float k = ease(filmT / 7); const vec2 w = turn({0, 1}, -20 + 28 * k); return std::pair(onGround(o + w * (4.2f + 3.6f * k), 1.f + .9f * k), f + vec3(0, .65f, 0)); }, 48);
    g.record("fire", 7, [&](float t) { in.jump = (t > 1.5f && t < 1.7f) || (t > 2.4f && t < 2.6f); });
}});

shots.push_back({"moon", [&] {
    go(11530, 8700); air(1.5f, .3f); double h;
    for (h = 20; h < 30; h += .05) { when(2026, 7, 29 + (h >= 24), h >= 24 ? h - 24 : h); if (c->m_astroState.moonDirection.y > .30f && c->m_astroState.sunDirection.y < -.10f) break; }
    vec2 s = moonWay(), best(11530, 8600); float most = -1;
    for (float x = 11300; x < 12000; x += 20) for (float z = 8200; z < 8800; z += 20) { if (H(x, z) > sea + 1.5f || H(x, z) < sea - 1) continue; float k = 0; for (float a = 5; a < 400; a += 5) { if (H(x + s.x * a, z + s.y * a) > sea) break; k = a; } if (k > most) most = k, best = {x, z}; }
    go(best.x, best.y); const vec3 e = onGround(best, 1.8f);
    cam([=] { return std::pair(e + vec3(0, .12f * float(filmT), 0), e + vec3(s.x, .17f + .12f * float(filmT), s.y)); }, 62);
    g.record("moon", 6);
}});
