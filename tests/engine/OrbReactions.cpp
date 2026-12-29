/**
 * @file OrbReactions.cpp
 * @brief What the eyes do: glances, fright, sleep.
 */

#include "Harness.h"

const sf::Vector2u testWindow{960, 540};

int main()
{
    {
        TestGame g;
        auto c = g.camp;
        auto& E = c->m_entityManager;
        auto& t = E.getTransform(c->m_player);
        auto& in = E.getInput(c->m_player);
        auto wait = [&](float s)
        {
            g.wait(s);
        };

        auto& P = c->m_orbs->m_orbPhysics;
        wait(1);

        wait(1);
        t.pos.y = c->heightAt(t.pos.x, t.pos.z);
        t.setRotation(0, 0, 0);
        ck("settings per species", c->m_orbs->m_orbMovements.size() == 7 && c->m_orbs->m_orbFancyMovements.size() == 5 &&
                                       c->m_orbs->m_orbMovements[4].strength == 6.5f && c->m_orbs->m_orbFancyMovements[1].angle == 60);

        auto step = [&](int n)
        {
            while (n--)
            {
                c->updateOrbPhysics(1 / 60.f);
                c->updateOrbEyes(1 / 60.f);
            }
        };
        auto near = [&](const OrbBody& b, float d)
        {
            return glm::distance(b.position, glm::dvec3(t.pos.x, t.pos.y, t.pos.z)) < d;
        };
        auto drawn = [&](SoAEntityHandle h)
        {
            auto& e = E.getEyes(h);
            return E.getTransform(h).orientation() *
                   glm::normalize(glm::vec3(e.gazeDirection.x * .57735f, e.gazeDirection.y * .57735f, -1));
        };
        auto share = [&](float d, auto pred)
        {
            int n = 0, k = 0;
            for (auto& b : P.bodies())
                if (near(b, d))
                {
                    n++;
                    k += pred(b);
                }
            return n ? 100. * k / n : 0.;
        };
        auto mood = [&](EyeMood m)
        {
            return [&, m](const OrbBody& b)
            {
                return E.getEyes(b.owner).mood == m;
            };
        };
        // quiet day
        step(60 * 25);
        t.velocity = {};
        double sc = 0;
        int k = 0;
        for (int i = 0; i < 30; i++)
        {
            step(60);
            sc += share(250, mood(EyeMood::Scared));
            k++;
        }
        printf("  quiet day: %.1f%% scared, %.1f%% sleepy\n", sc / k, share(250, mood(EyeMood::Sleepy)));
        ck("mostly calm when nothing happens", sc / k < 5 && share(250, mood(EyeMood::Sleepy)) == 0);
        // jumps: where do they look just before a bounce
        {
            std::map<int, int> was;
            int n = 0, ok = 0, first = 0;
            double off = 0, lead = 0;
            for (int f = 0; f < 60 * 20; f++)
            {
                std::vector<std::tuple<SoAEntityHandle, glm::vec3, float>> pre;
                for (auto& b : P.bodies())
                {
                    if (!near(b, 200)) continue;
                    auto& o = E.getOrb(b.owner);
                    if (o.trip.mood == OrbMood::Bouncing && b.supported && b.holdsAttitude && o.trip.aim &&
                        E.getEyes(b.owner).feelingTime <= 0)
                        pre.push_back({b.owner, drawn(b.owner), o.trip.sincePush});
                }
                step(1);
                for (auto& [h, v, sp] : pre)
                {
                    auto& o = E.getOrb(h);
                    if (o.trip.mood != OrbMood::Bouncing || o.trip.sincePush > .02 || o.trip.expectedHop <= 0 ||
                        sp < .05)
                        continue;
                    auto& T = E.getTransform(h);
                    glm::vec2 want = glm::normalize(glm::vec2(o.trip.aim->x - T.pos.x, o.trip.aim->z - T.pos.z)),
                              got = glm::normalize(glm::vec2(v.x, v.z));
                    float a = glm::degrees(std::acos(glm::clamp(glm::dot(want, got), -1.f, 1.f)));
                    n++;
                    ok += a < 8;
                    off += a;
                }
            }
            printf("  %d jumps: eyes were %.1f deg off the landing place on average, %.0f%% within 8\n", n,
                   off / std::max(n, 1), 100. * ok / std::max(n, 1));
            ck("looks where it is about to jump", n > 50 && ok > n * .9);
        }
        // walk past resting orbs
        {
            std::set<uint32_t> saw, front, behind, sawB;
            int inSync = 0, maxNow = 0;
            std::vector<std::pair<int, SoAEntityHandle>> spots;
            for (auto& b : P.bodies())
            {
                if (!near(b, 250) || !b.asleep) continue;
                int q = 0;
                for (auto& o : P.bodies()) q += o.asleep && glm::distance(o.position, b.position) < 14;
                spots.push_back({-q, b.owner});
            }
            std::stable_sort(spots.begin(), spots.end(), [](auto& a, auto& b) { return a.first < b.first; });
            double off = 0;
            int offN = 0;
            for (int w = 0; w < 12; w++)
            {
                auto p = E.getTransform(spots[w * 5].second).pos;
                for (int f = 0; f < 60 * 16; f++)
                {
                    float u = f / 60.f * 1.8f - 14;
                    t.pos = {p.x + u, 0, p.z + 1.5f};
                    t.pos.y = c->heightAt(t.pos.x, t.pos.z) + .0f;
                    t.velocity = {1.6f, 0, 0};
                    step(1);
                    auto face = c->playerFace();
                    int now = 0;
                    for (auto& b : P.bodies())
                    {
                        if (E.getOrb(b.owner).trip.mood != OrbMood::Resting || E.getEyes(b.owner).feelingTime > 0)
                            continue;
                        auto d = face - glm::vec3(b.position);
                        float L = glm::length(d);
                        if (L > 13) continue;
                        float dt_ = glm::dot(d / L, b.orientation * glm::vec3(0, 0, -1));
                        auto id = b.owner.index;
                        bool g = E.getEyes(b.owner).glanceTime > 0 && E.getEyes(b.owner).lookTarget;
                        if (dt_ > .3)
                        {
                            front.insert(id);
                            if (g) saw.insert(id);
                        }
                        if (dt_ < 0 && g) sawB.insert(id);
                        if (g)
                        {
                            now++;
                            if (dt_ > .88)
                            {
                                off += glm::degrees(std::acos(glm::clamp(glm::dot(drawn(b.owner), d / L), -1.f, 1.f)));
                                offN++;
                            }
                        }
                    }
                    maxNow = std::max(maxNow, now);
                }
            }
            t.velocity = {};
            printf("  walked past %zu facing me: %zu glanced (at most %d at once), %zu of those behind; gaze %.1f deg "
                   "off\n",
                   front.size(), saw.size(), maxNow, sawB.size(), off / std::max(offN, 1));
            ck("orbs glance at whoever walks by", front.size() > 10 && saw.size() >= front.size() * .7);
            ck("but not through the back of the head", sawB.empty());
        }
        // push one with the controls
        {
            std::set<uint32_t> used;
            int shoved = 0, scared = 0, wide = 0;
            for (int k = 0; k < 12 && shoved < 5; k++)
            {
                SoAEntityHandle h{};
                for (auto& b : P.bodies())
                    if (E.getTag(b.owner) == "orb" && b.asleep && !used.count(b.owner.index) &&
                        E.getOrb(b.owner).radius > .6 && E.getOrb(b.owner).radius < 1 &&
                        E.getEyes(b.owner).feelingTime <= 0 && E.getEyes(b.owner).annoyance == 0)
                    {
                        h = b.owner;
                        break;
                    }
                if (!h.valid()) break;
                used.insert(h.index);
                auto p = E.getTransform(h).pos;
                t.pos = {p.x, c->heightAt(p.x, p.z + 3), p.z + 3};
                t.velocity = {};
                bool touched = false, sc = false;
                float pupils = 0;
                for (int i = 0; i < 240; i++)
                {
                    auto q = E.getTransform(h).pos;
                    t.setRotation(0, glm::degrees(std::atan2(-(q.x - t.pos.x), -(q.z - t.pos.z))), 0);
                    in.forward = !touched;
                    bool calm = E.getEyes(h).feelingTime <= 0;
                    float before = E.getEyes(h).sinceShove;
                    c->sMovement(1 / 60.f);
                    auto& y = E.getEyes(h);
                    if (!touched && y.sinceShove < before)
                    {
                        if (!calm) break;
                        touched = true;
                        sc = y.mood == EyeMood::Scared;
                    }
                    if (touched) pupils = std::max(pupils, y.pupilDilation);
                }
                in.forward = false;
                t.velocity = {};
                if (!touched) continue;
                shoved++;
                scared += sc;
                wide += pupils > 1.5f;
            }
            printf("  walked into %zu, shoved %d: %d scared at once, %d with wide pupils\n", used.size(), shoved,
                   scared, wide);
            ck("a shove scares it", shoved >= 3 && scared == shoved && wide == shoved);
        }
        // toss
        {
            std::vector<SoAEntityHandle> v;
            for (auto& b : P.bodies())
                if (near(b, 60)) v.push_back(b.owner);
            P.toss({t.pos.x, t.pos.y, t.pos.z}, 60, 10);
            step(45);
            int s = 0;
            for (auto h : v) s += E.getEyes(h).mood == EyeMood::Scared;
            printf("  tossed %zu: %d scared", v.size(), s);
            int later[3];
            for (int j = 0; j < 3; j++)
            {
                step(60 * (j ? 8 : 4));
                later[j] = 0;
                for (auto h : v) later[j] += E.getEyes(h).mood == EyeMood::Scared;
                printf(", %d after %d s", later[j], j == 0 ? 5 : j == 1 ? 13 : 21);
            }
            puts("");
            ck("a toss scares them all, and they get over it", s == (int)v.size() && later[2] < (int)v.size() * .15);
        }
        // evening and night
        {
            for (double h : {17., 19., 20., 21., 0.})
            {
                c->m_gameTimeOfDay = h;
                c->updateAstronomySystem();
                step(60 * 4);
                int sl = 0, rs = 0, mv = 0;
                for (auto& b : P.bodies())
                    if (near(b, 250))
                    {
                        auto m = E.getEyes(b.owner).mood;
                        if (b.asleep && E.getOrb(b.owner).trip.mood == OrbMood::Resting)
                        {
                            rs++;
                            sl += m == EyeMood::Sleepy;
                        }
                        else mv += m == EyeMood::Sleepy;
                    }
                printf("  %02.0f:00 sun %.0f deg: %d of %d resting are sleepy, %d of the moving\n", h,
                       glm::degrees(std::asin(c->m_astroState.sunDirection.y)), sl, rs, mv);
                if (h == 0) ck("rests sleepily at night, but moves wide awake", sl > rs * .9 && mv == 0);
            }
            c->m_gameTimeOfDay = 12;
            c->updateAstronomySystem();
            step(120);
            ck("awake again by day", share(250, mood(EyeMood::Sleepy)) == 0);
        }
        {
            double e = 0;
            int N = 600;
            for (int i = 0; i < N; i++)
            {
                c->updateOrbPhysics(1 / 60.f);
                sf::Clock q;
                c->updateOrbEyes(1 / 60.f);
                e += q.getElapsedTime().asMicroseconds() / 1e3;
            }
            printf("  eyes and reactions take %.3f ms a frame\n", e / N);
        }
        // picture: a crowd tossed, seen from close by
        {
            SoAEntityHandle h{};
            for (auto& b : P.bodies())
                if (E.getTag(b.owner) == "orbFancy" && E.getOrb(b.owner).speciesIdx < 3 && b.asleep &&
                    E.getOrb(b.owner).radius > .8)
                {
                    h = b.owner;
                    break;
                }
            if (h.valid())
            {
                auto& T = E.getTransform(h);
                auto f = T.orientation() * glm::vec3(0, 0, -1);
                t.velocity = {};
                t.pos = {T.pos.x + f.x * 4, 0, T.pos.z + f.z * 4};
                t.pos.y = c->heightAt(t.pos.x, t.pos.z);
                t.setRotation(0, glm::degrees(std::atan2(f.x, f.z)), 0);
                E.getEyes(h).glanceWait = 0;
                g.run(50);
                E.getEyes(h).nextBlink = 3;
                g.snap("OrbReactions_r0");
                P.bodies()[E.getOrb(h).body].startled = true;
                P.bodies()[E.getOrb(h).body].startledFrom = {t.pos.x, t.pos.y + 1.7, t.pos.z};
                g.run(60);
                E.getEyes(h).nextBlink = 3;
                g.snap("OrbReactions_r1");
            }
        }
        c.reset();
        ck("no OpenGL errors on any frame", glErrs == 0);
    }
    return failures != 0;
}
