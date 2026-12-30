// The scenes photos.cpp can take: a name, then where to go, when, the weather and the camera.

shots.push_back({"01_harbour_morning", [&] {
    go(11874, 8309);
    when(2026, 8, 4, 8.2);
    air(2.5f, .4f);
    vec3 p = plant("Bulrushes", {11874, 8309}, 90, 3);
    vec2 to = glm::normalize(vec2(11480, 8640) - vec2(p.x, p.z));
    vec3 e = onGround(vec2(p.x, p.z) - to * 7.f, 2.2f);
    still(e, e + vec3(to.x, -.05f, to.y), 50);
    take("01_harbour_morning", 1);
}});

shots.push_back({"02_bridge_golden", [&] {
    go(11650, 8050);
    when(2026, 8, 4, 18.5);
    air(2, .3f);
    auto& b = bridge();
    vec2 mid = b.m_from + b.m_way * (b.length() * .5f), e = mid + b.m_side * 45.f - b.m_way * 25.f;
    still({e.x, sea + 1.3f, e.y}, {mid.x, b.heightBeside(mid) + 3, mid.y}, 55);
    take("02_bridge_golden", 1);
}});

shots.push_back({"03_bridge_deck", [&] {
    go(11650, 8050);
    when(2026, 8, 4, 8.6);
    air(3, .4f);
    auto& b = bridge();
    vec2 q = b.m_from + b.m_way * 34.f;
    me.pos = {q.x, b.heightBeside(q), q.y};
    c->becomeCharacter(0);
    g.run(2);
    auto& o = self();
    o.position = o.previous = glm::dvec3(q.x, b.heightBeside(q) + .5, q.y);
    c->m_played->m_characterControl.reset(-b.m_way);
    g.wait(.8f);
    vec2 e = b.m_from + b.m_way * 28.f + b.m_side * .9f;
    still({e.x, b.heightBeside(e) + 1.1f, e.y}, {q.x, b.heightBeside(q) + .9f, q.y}, 55);
    take("03_bridge_deck");
}});

shots.push_back({"04_barrens_friend", [&] {
    go(barrens.x, barrens.y);
    when(2026, 8, 4, 17.7);
    air(3, .4f);
    vec3 r = rock(barrens, 80, .9f, 1.6f);
    become(1, {r.x, r.z}, turn(sunWay(), 45), .5f);
    g.wait(1);
    lit(here(), 4.5f, 40, .7f, .3f, 50);
    take("04_barrens_friend");
}});

shots.push_back({"05_standing_stone", [&] {
    go(barrens.x, barrens.y);
    when(2026, 8, 4, 7.0);
    air(3, .3f);
    vec3 r = rock(barrens, 400, 4, 7);
    go(r.x + 6, r.z);
    vec2 s = sunWay();
    become(0, vec2(r.x, r.z) + turn(s, 40) * 4.5f, turn(s, 140));
    still(onGround(vec2(r.x, r.z) + turn(s, 65) * 13.f, 1.0f), r + vec3(0, 2.6f, 0), 45);
    take("05_standing_stone");
}});

shots.push_back({"06_old_pine", [&] {
    go(9560, 9420);
    when(2026, 8, 4, 9.5);
    air(2, .3f);
    vec3 t = tree("OldPine", {9560, 9420}, 700);
    go(t.x + 5, t.z);
    become(2, vec2(t.x, t.z) + turn(sunWay(), 40) * 2.6f, turn(sunWay(), 50));
    lit(t, 13, 45, .9f, 7, 72);
    take("06_old_pine");
}});

shots.push_back({"07_old_oak", [&] {
    go(9560, 9420);
    when(2026, 8, 4, 10);
    air(2, .3f);
    for (auto k : {"OldOak", "OldHorseChestnut"}) {
        vec3 t = tree(k, {9560, 9420}, 900);
        go(t.x + 5, t.z);
        become(0, vec2(t.x, t.z) + turn(sunWay(), 20) * 4.f, turn(sunWay(), 40));
        float best = 0, open = -1;
        for (float o = -80; o <= 80; o += 20) {
            vec2 w = turn(sunWay(), o);
            float room = 99;
            for (auto& [q, cell] : c->m_wildPlants->m_trees) for (auto& x : cell.plants) {
                auto z = x.instance.positionAndScale;
                vec2 d = vec2(z.x, z.z) - vec2(t.x, t.z);
                float al = glm::dot(d, w);
                if (al > .5f && al < 32) room = std::min(room, glm::length(d - w * al) + (al < 24 ? 0.f : 1.f));
            }
            if (room > open) open = room, best = o;
        }
        lit(t, 25, best, 1.5f, 7.5f, 50);
        take((std::string("07_") + k).c_str());
    }
}});

shots.push_back({"08_forest_light", [&] {
    go(9000, 8000);
    when(2026, 8, 4, 6.9);
    air(2, .2f);
    for (int i = 0; i < 3; i++) {
        vec2 s = turn(sunWay(), 130 + i * 50);
        vec2 p(9000 + i * 22, 8000 + i * 18);
        still(onGround(p, 1.6f), onGround(p, 1.6f) + vec3(s.x, .14f, s.y), 58);
        take(("08_forest_light_" + std::to_string(i)).c_str());
    }
}});

shots.push_back({"09_walker", [&] {
    go(barrens.x, barrens.y);
    when(2026, 8, 4, 16.8);
    air(3, .25f);
    auto& v = ride("Walker", barrens + vec2(12, 12), turn(sunWay(), 50), 0);
    in.forward = true;
    g.wait(1.6f);
    chase(v, 5, -2.6f, .8f, 1.3f, 48);
    take("09_walker", .8f);
    in = CInput();
}});

shots.push_back({"10_buggy", [&] {
    go(barrens.x, barrens.y);
    when(2026, 8, 4, 17.2);
    air(3, .4f);
    auto& v = ride("Buggy", barrens + vec2(-20, 25), turn(sunWay(), -50), 1);
    in.forward = in.sprint = true;
    g.wait(1.5f);
    chase(v, 6, 3.4f, .8f, .8f, 50, 3);
    take("10_buggy", .7f);
    in = CInput();
}});

shots.push_back({"11_biplane", [&] {
    go(11530, 8700);
    when(2026, 8, 4, 16.8);
    air(3, .12f);
    vec2 w = turn(sunWay(), 60);
    auto& v = fly({11640, 8590}, 34, w, 0);
    g.wait(.5f);
    c->m_ride->m_lookingTo = turn(w, -90);
    chase(v, 5.5f, -5, 2.2f, 1, 50);
    take("11_biplane", .6f);
    chase(v, -4, -7, 3, .8f, 50);
    take("11_biplane_b", .2f);
    in = CInput();
}});

shots.push_back({"12_under_bridge", [&] {
    go(11650, 8050);
    when(2026, 8, 4, 16.5);
    air(2, .12f);
    auto& b = bridge();
    vec2 mid = b.m_from + b.m_way * (b.length() * .5f), w = b.m_side;
    if (glm::dot(w, sunWay()) < 0) w = -w;
    printf("mid height %.1f bed %.1f\n", b.heightBeside(mid), H(mid.x, mid.y));
    auto& v = fly(mid - w * 30.f, 3.6f, w, 0);
    g.wait(.35f);
    vec2 e = mid + w * 21.f + b.m_way * 6.f;
    Vehicle* q = &v;
    cam([=] { return std::pair(vec3(e.x, sea + 2.4f, e.y), q->position() + vec3(0, 2, 0)); }, 50);
    for (int i = 0; i < 9; i++) {
        g.wait(.12f);
        g.snap("12_under_bridge_" + std::to_string(i));
        g.run(1);
    };
    in = CInput();
}});

shots.push_back({"13_craft", [&] {
    go(11862, 8291);
    when(2026, 8, 4, 17.9);
    air(3.5f, .15f);
    vec2 out = glm::normalize(vec2(11480, 8640) - vec2(11800, 8330));
    auto& v = ride("Watercraft", {11862, 8291}, out, 2);
    in.forward = in.sprint = true;
    g.wait(3);
    chase(v, 8, 5, 1.3f, .7f, 48);
    take("13_craft", 1);
    chase(v, -9, 4, 2.4f, .5f, 50);
    take("13_craft_wake", 1);
    in = CInput();
}});

shots.push_back({"14_moonlight", [&] {
    go(11530, 8700);
    air(1.5f, .35f);
    double h;
    for (h = 20; h < 30; h += .05) {
        when(2026, 7, 29 + (h >= 24), h >= 24 ? h - 24 : h);
        if (c->m_astroState.moonDirection.y > .30f && c->m_astroState.sunDirection.y < -.10f) break;
    }
    vec2 s = moonWay(), best(11530, 8600);
    float most = -1;
    for (float x = 11300; x < 12000; x += 20) for (float z = 8200; z < 8800; z += 20) {
        if (H(x, z) > sea + 1.5f || H(x, z) < sea - 1) continue;
        float k = 0;
        for (float a = 5; a < 400; a += 5) {
            if (H(x + s.x * a, z + s.y * a) > sea) break;
            k = a;
        }
        if (k > most) most = k, best = {x, z};
    }
    printf("moon at %.2f, water for %.0f m\n", h, most);
    go(best.x, best.y);
    vec3 e = onGround(best, 1.8f);
    still(e, e + vec3(s.x, .17f, s.y), 62);
    take("14_moonlight", 1);
}});

shots.push_back({"15_eclipse", [&] {
    go(11874, 8309);
    c->m_latitude = 48.95f;
    c->m_longitude = -54.6f;
    double best = 16;
    float least = 9;
    for (double h = 15.5; h < 17; h += .003) {
        when(2024, 4, 8, h);
        if (c->m_astroState.eclipse.sunVisible < least) least = c->m_astroState.eclipse.sunVisible, best = h;
    }
    when(2024, 4, 8, best);
    printf("eclipse at %.3f, %.4f uncovered\n", best, least);
    air(2, .12f);
    vec3 s = c->m_astroState.sunDirection.x == 0 ? vec3(0, 1, 0) : vec3(c->m_astroState.sunDirection.x, c->m_astroState.sunDirection.y, c->m_astroState.sunDirection.z);
    vec3 e(11850, sea + 2.5f, 8340);
    still(e, e + vec3(s.x, s.y * .62f, s.z), 52);
    take("15_eclipse", 1);
    still(e, e + s, 9);
    take("15_eclipse_close", 1);
}});

shots.push_back({"16_blood_moon", [&] {
    go(barrens.x, barrens.y);
    double best = 3.4;
    float d = 9;
    when(2025, 3, 14, best);
    (void)d;
    air(1.5f, .1f);
    auto m = c->m_astroState.moonDirection;
    vec3 e = onGround(barrens, 2);
    still(e, e + vec3(m.x, m.y, m.z), 8);
    take("16_blood_moon_close", 1);
    still(e, e + vec3(m.x, m.y * .6f, m.z), 55);
    take("16_blood_moon");
}});

shots.push_back({"17_night_buggy", [&] {
    go(9560, 9420);
    when(2026, 7, 14, 22.5);
    air(2, .3f);
    auto& v = ride("Buggy", {9560, 9420}, {-.5f, .86f}, 1);
    in.forward = true;
    g.wait(1.2f);
    chase(v, -6.5f, -2.6f, 2.2f, 1.2f, 55);
    take("17_night_buggy", .5f);
    chase(v, 5.5f, 3.5f, 1.3f, .9f, 50);
    take("17_night_buggy_b", .3f);
    chase(v, -2.5f, 6, 1.6f, .9f, 60);
    take("17_night_buggy_c", .3f);
    in = CInput();
}});

shots.push_back({"18_surf", [&] {
    go(11874, 8309);
    when(2026, 8, 4, 9);
    air(9.5f, .65f, 60);
    g.wait(3);
    vec2 p(11874, 8309);
    for (int i = 0; i < 300 && H(p.x, p.y) > sea + .5f; i++) {
        vec2 best = p;
        for (int k = 0; k < 8; k++) {
            vec2 q = p + turn({1, 0}, k * 45);
            if (H(q.x, q.y) < H(best.x, best.y)) best = q;
        }
        p = best;
    }
    vec2 down(0);
    for (int k = 0; k < 16; k++) {
        vec2 q = turn({1, 0}, k * 22.5f);
        if (H(p.x + q.x * 8, p.y + q.y * 8) < H(p.x + down.x * 8, p.y + down.y * 8)) down = q;
    }
    for (int i : {60, -60}) {
        vec2 w = turn(down, i);
        vec3 e = onGround(p, .8f);
        still(e, e + vec3(w.x, -.12f, w.y), 58);
        take(i > 0 ? "18_surf_a" : "18_surf_b", 1.5f);
    }
}});

shots.push_back({"19_friends", [&] {
    go(barrens.x, barrens.y);
    when(2026, 8, 4, 16.5);
    air(3, .3f);
    vec2 s = turn(sunWay(), 30), x(-s.y, s.x), p = barrens;
    float least = 1e9f;
    for (int i = -30; i <= 30; i++) for (int j = -30; j <= 30; j++) {
        vec2 q = barrens + vec2(i, j);
        float k = 0;
        for (auto* cells : {&c->m_wildPlants->m_plants, &c->m_wildPlants->m_rocks, &c->m_wildPlants->m_trees}) for (auto& [key, cell] : *cells) for (auto& r : cell.plants) {
            vec2 d = vec2(r.instance.positionAndScale.x, r.instance.positionAndScale.z) - q;
            float a = glm::dot(d, s), b = std::abs(glm::dot(d, x));
            if (a > -1.2f && a < 4.6f && b < 2.6f) k += 1;
        }
        k += .01f * std::hypot(i, j);
        if (k < least) least = k, p = q;
    }
    printf("in the way %.1f\n", least);
    clearOrbs(p, 40);
    fancy(0, p, .46f, s);
    fancy(1, p + x * 1.15f, .46f, s);
    fancy(2, p - x * 1.15f, .46f, s);
    g.wait(1);
    vec3 e = onGround(p + s * 3.6f, .75f);
    still(e, onGround(p, .55f), 45);
    for (int i = 0; i < 90; i++) {
        pose(p, 8, [=] { return e; }, EyeMood::Surprised);
        g.run(1);
    }
    take("19_friends", .05f);
}});

shots.push_back({"20_animals", [&] {
    go(barrens.x, barrens.y);
    when(2026, 8, 4, 16.8);
    air(3, .3f);
    vec2 p = barrens + vec2(8, -6);
    vec2 s = turn(sunWay(), 25), x(-s.y, s.x);
    clearOrbs(p, 50);
    float R[] = {.8f, 1.15f, .8f, 1.3f, .45f, .6f, .65f}, X[] = {-2.6f, -4.9f, 2.5f, 4.9f, .55f, -1, 1.35f}, Z[] = {.3f, -.8f, .1f, -.9f, 1.2f, .9f, -.5f};
    for (int i = 0; i < 7; i++) animal(i, p + x * X[i] + s * Z[i], R[i], s);
    g.wait(1);
    vec3 e = onGround(p + s * 9.f, 1.3f);
    still(e, onGround(p, .9f), 50);
    for (int i = 0; i < 60; i++) {
        pose(p, 9, [=] { return e; }, EyeMood::Surprised);
        g.run(1);
    }
    take("20_animals", .1f);
    vec3 e2 = onGround(p + x * -2.6f + s * 3.f, .95f);
    still(e2, onGround(p + x * -2.6f + s * .3f, .75f), 42);
    for (int i = 0; i < 60; i++) {
        pose(p, 9, [=] { return e2; }, EyeMood::Surprised);
        g.run(1);
    }
    take("20_wolf", .1f);
}});

shots.push_back({"21_birds", [&] {
    go(barrens.x, barrens.y);
    when(2026, 8, 4, 16.8);
    air(3, .2f);
    for (int i = 0; i < 7; i++) {
        fancy(3, barrens + vec2(i * 5 - 15, 8), .5f, {1, 0});
        fancy(4, barrens + vec2(i * 4 - 12, -8), .3f, {1, 0});
    }
    for (int k = 0; k < 2; k++) {
        int body = -1;
        for (sf::Clock w; w.getElapsedTime().asSeconds() < 40 && body < 0;) {
            g.run(1);
            for (int i = 0; i < (int)P.bodies().size(); i++) {
                auto& o = E.getOrb(P.bodies()[i].owner);
                if (P.bodies()[i].parts && o.speciesIdx == 3 + k && o.trip.mood == OrbMood::Flying && P.bodies()[i].position.y > H(P.bodies()[i].position.x, P.bodies()[i].position.z) + (k ? 2.2 : 5)) body = i;
            }
        }
        if (body < 0) {
            printf("none flies\n");
            continue;
        }
        auto who = P.bodies()[body].owner;
        cam([=, &E] { auto t = E.getTransform(who); vec3 at(t.pos.x, t.pos.y, t.pos.z); vec2 h = Heading::of(t.orientation()), q(-h.y, h.x); if (glm::dot(q, sunWay()) < 0) q = -q; float f = k ? .55f : 1; return std::pair(at + vec3(h.x * 2.6f + q.x * 1.3f, .1f, h.y * 2.6f + q.y * 1.3f) * f, at); }, 50);
        for (int t = 0; t < 5; t++) take(((k ? "21_wasp_" : "21_bird_") + std::to_string(t)).c_str(), .7f);
        photoCamera = nullptr;
    }
}});

shots.push_back({"22_splash", [&] {
    go(11862, 8291);
    when(2026, 8, 4, 10);
    air(2, .3f);
    vec2 out = glm::normalize(vec2(11480, 8640) - vec2(11800, 8330));
    vec2 p = vec2(11830, 8330);
    for (int i = 0; i < 80 && H(p.x, p.y) > sea - 2.5f; i++) p += out * 2.f;
    vec2 w = turn(sunWay(), 35);
    become(1, p, w, 9);
    vec3 e(p.x + w.x * 5, sea + .8f, p.y + w.y * 5);
    still(e, {p.x, sea + .7f, p.y}, 48);
    for (sf::Clock k; k.getElapsedTime().asSeconds() < 4 && self().submerged < .3f;) g.run(1);
    take("22_splash_a", .10f);
    take("22_splash_b", .12f);
}});

shots.push_back({"23_dive", [&] {
    go(11862, 8291);
    when(2026, 8, 4, 12);
    air(2, .2f);
    vec2 out = glm::normalize(vec2(11480, 8640) - vec2(11800, 8330));
    vec2 p(11830, 8330);
    for (int i = 0; i < 200 && H(p.x, p.y) > sea - 5.f; i++) p += out * 1.f;
    printf("depth %.1f\n", sea - H(p.x, p.y));
    auto& v = ride("Watercraft", {11862, 8291}, out, 2);
    static_cast<Watercraft&>(v).m_position = glm::dvec3(p.x, sea, p.y);
    in.forward = true;
    in.crouch = true;
    g.wait(4);
    printf("down %.1f\n", v.depth());
    cam([&, q = &v] { vec2 h = q->heading(), x(-h.y, h.x); vec3 at = q->position(); vec3 e = at + vec3(h.x * 4 + x.x * 2.4f, .5f, h.y * 4 + x.y * 2.4f); e.y = std::min(std::max(e.y, H(e.x, e.z) + .3f), sea - .6f); return std::pair(e, at + vec3(0, .7f, 0)); }, 60);
    take("23_dive", .6f);
    in = CInput();
}});

shots.push_back({"24_berries", [&] {
    go(barrens.x, barrens.y);
    when(2026, 8, 4, 16.5);
    air(2, .15f);
    for (int k = 0; k < 20; k++) {
        int near = 0;
        for (auto& [a1, cell] : c->m_wildPlants->m_plants) for (auto& r : cell.plants) near += glm::distance(vec2(r.instance.positionAndScale.x, r.instance.positionAndScale.z), barrens) < 70;
        if (near > 200) break;
        g.wait(.5f);
    }
    int i = 0;
    for (auto k : {"BlueberryBush", "PartridgeberryPatch", "PitcherPlant"}) {
        auto* m = Assets::Instance().getModel(k);
        vec3 p(0);
        float least = 1e9f;
        vec2 w = turn(sunWay(), 25), x(-w.y, w.x);
        for (auto& [a1, cell] : c->m_wildPlants->m_plants) for (auto& r : cell.plants) {
            if (&c->m_wildPlants->m_kinds[r.kind].model->model() != m) continue;
            vec3 q(r.instance.positionAndScale);
            if (glm::distance(vec2(q.x, q.z), barrens) > 110) continue;
            float n = 0;
            for (auto* cells : {&c->m_wildPlants->m_plants, &c->m_wildPlants->m_rocks, &c->m_wildPlants->m_trees}) for (auto& [a2, o] : *cells) for (auto& z : o.plants) {
                vec2 d = vec2(z.instance.positionAndScale.x, z.instance.positionAndScale.z) - vec2(q.x, q.z);
                float al = glm::dot(d, w), of = std::abs(glm::dot(d, x));
                if (al > .4f && al < 4.5f && of < 1.5f) n += 1;
                if (al < -1 && al > -9 && of < 4) n -= .06f;
            }
            if (n < least) least = n, p = q;
        }
        lit(p, i == 2 ? 2.4f : 1.9f, 25, i == 2 ? .7f : .75f, i == 2 ? .45f : .2f, 45);
        i++;
        take((std::string("24_") + k).c_str());
    }
}});

shots.push_back({"25_aerial", [&] {
    go(barrens.x, barrens.y);
    when(2026, 8, 4, 9);
    air(4, .35f);
    vec2 s = turn(sunWay(), 160);
    vec3 e = onGround(barrens, 95);
    still(e, e + vec3(s.x, -.24f, s.y), 58);
    take("25_aerial", 1);
}});

shots.push_back({"26_fence", [&] {
    go(10441, 9708);
    when(2026, 8, 4, 9);
    air(3, .15f);
    for (int k = 0; k < 2; k++) {
        vec3 at = onGround({10441, 9708}, 0);
        lit(at, 13, k ? -45 : 40, 1.7f, 1, 52);
        take(k ? "26_fence_b" : "26_fence");
    }
}});

shots.push_back({"27_playing", [&] {
    go(barrens.x, barrens.y);
    when(2026, 8, 4, 9);
    air(2.5f, .3f);
    photoHidesHud = false;
    become(0, barrens + vec2(3, 3), turn(sunWay(), 150));
    in.forward = true;
    g.wait(2);
    take("27_playing");
    in = CInput();
}});

shots.push_back({"28_cockpit", [&] {
    go(11530, 8700);
    when(2026, 8, 4, 9.5);
    air(3, .4f);
    vec2 w = glm::normalize(vec2(11480, 8640) - vec2(11874, 8309));
    fly({11850, 8330}, 45, w, 0);
    photoCamera = nullptr;
    photoHidesHud = false;
    g.wait(2.5f);
    take("28_cockpit");
    g.act(InputAction::SwitchView);
    g.wait(2);
    take("28_third_person");
    in = CInput();
}});

shots.push_back({"29_garage", [&] {
    go(11874, 8309);
    when(2026, 8, 4, 8.6);
    air(2.5f, .15f);
    vec2 o(11874, 8309), w = turn(sunWay(), 30), x(-w.y, w.x);
    const char* K[] = {"Walker", "Biplane", "Buggy"};
    float X[] = {-4.6f, 0, 4.6f}, Z[] = {2.5f, -2.5f, 2.5f}, T[] = {15, 25, -25};
    for (int i = 0; i < 3; i++) printf("%s %d\n", K[i], (int)c->m_vehicles->addVehicle(K[i], o + x * X[i] + w * Z[i], turn(w, T[i])));
    vec3 e = onGround(o + w * 11.5f, 1.7f);
    still(e, onGround(o, 1.2f), 55);
    take("29_garage");
    e = onGround(o + turn(w, 25) * 10.f, .9f);
    still(e, onGround(o, 1.4f), 60);
    take("29_garage_b");
}});

shots.push_back({"30_choose", [&] {
    { std::ifstream f("open_world.txt"); std::ofstream t("choose_world.txt"); for (std::string l; std::getline(f, l);) t << l << "\n"; t << "Character choose\n"; } photoCamera = nullptr;
    g.changeScene("CAMP", std::make_shared<Scene_IC_Camp>(g, "choose_world.txt"), false, true);
    auto k = std::dynamic_pointer_cast<Scene_IC_Camp>(g.currentScene());
    k->m_gameTimeOfDay = 7.6;
    g.wait(4);
    g.snap("30_choose");
    g.run(3);
    printf("took %s\n", "30_choose");
}});

shots.push_back({"25b_aerial_bridge", [&] {
    go(11650, 8050);
    when(2026, 8, 4, 9);
    air(3, .3f);
    auto& b = bridge();
    vec2 mid = b.m_from + b.m_way * (b.length() * .5f), e = mid - b.m_side * 95.f + b.m_way * 60.f;
    still({e.x, 48, e.y}, {mid.x, 6, mid.y}, 50);
    take("25b_aerial_bridge", 1);
}});

shots.push_back({"31_sunset_flight", [&] {
    go(11530, 8700);
    when(2026, 8, 4, 18.75);
    air(3, .4f);
    vec2 s = sunWay(), w = turn(s, 70);
    auto& v = fly(vec2(11600, 8600) - w * 14.f, 30, w, 0);
    g.wait(.6f);
    Vehicle* q = &v;
    cam([=] { vec3 at = q->position(); return std::pair(at + vec3(-s.x * 10, -1.6f, -s.y * 10), at + vec3(0, .6f, 0)); }, 60);
    take("31_sunset_flight", .5f);
    in = CInput();
}});
