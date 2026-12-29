/**
 * @file OrbMoods.cpp
 * @brief Moods, and turning to look. Trials that a passing orb spoils are repeated with another.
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
        auto dist = [&](const OrbBody& b)
        {
            return glm::distance(b.position, glm::dvec3(t.pos.x, t.pos.y, t.pos.z));
        };
        auto B = [&](SoAEntityHandle h) -> OrbBody&
        {
            return P.bodies()[E.getOrb(h).body];
        };
        auto put = [&](glm::vec3 p)
        {
            t.velocity = {};
            t.pos = {p.x, c->heightAt(p.x, p.z), p.z};
        };
        auto rest = [&](const OrbBody& b)
        {
            return b.asleep && E.getOrb(b.owner).trip.mood == OrbMood::Resting;
        };
        auto tilt = [&](const OrbBody& b)
        {
            return glm::degrees(std::acos(glm::clamp((b.orientation * glm::vec3(0, 1, 0)).y, -1.f, 1.f)));
        };
        auto bear = [&](const OrbBody& b)
        {
            auto f = c->playerFace();
            return std::abs(glm::degrees(
                Heading::angleTo(Heading::of(b.orientation), Heading::flat(f) - Heading::flat(b.position))));
        };
        std::map<EyeMood, const char*> N;
        for (int i = 0; i < 8; i++) N[(EyeMood)i] = c->m_orbs->m_eyeBehaviour.expressions[i].name;
        auto home = t.pos;
        t.pos.x += 600;
        t.pos.y = c->heightAt(t.pos.x, t.pos.z);
        step(60 * 20);
        t.pos = home;
        step(60 * 15);
        // nothing going on
        {
            std::map<EyeMood, int> n;
            int all = 0, turning = 0;
            for (int s = 0; s < 40; s++)
            {
                step(60);
                for (auto& b : P.bodies())
                    if (dist(b) < 250)
                    {
                        n[E.getEyes(b.owner).mood]++;
                        all++;
                        turning += E.getOrb(b.owner).turning;
                    }
            }
            printf("  quiet day:");
            for (auto& [k, v] : n) printf(" %s %.1f%%", N[k], 100. * v / all);
            printf(", turning %.1f%%\n", 100. * turning / all);
            ck("mostly calm", n[EyeMood::Calm] > all * .9);
        }
        // turning round
        {
            c->m_orbs->m_orbsReact = false;

            struct S
            {
                SoAEntityHandle h;
                glm::dvec3 p;
                float r, a;
            };

            std::vector<S> v;
            for (auto& b : P.bodies())
                if (rest(b) && dist(b) < 95 && dist(b) > 4) v.push_back({b.owner, b.position, b.groundRadius, bear(b)});
            c->m_orbs->m_orbsWatchPlayer = true;
            for (auto& s : v) E.getOrb(s.h).trip.restTime = 100;
            double worst = 0;
            int ok = 0, slept = 0, n = 0;
            double drift = 0, tl = 0, t0 = 0;
            std::vector<double> dr;
            step(60 * 5);
            for (auto& s : v)
            {
                auto& b = B(s.h);
                if (E.getOrb(s.h).trip.mood != OrbMood::Resting) continue;
                n++;
                float a = bear(b);
                ok += a < 30;
                worst = std::max(worst, (double)a);
                slept += b.asleep;
                dr.push_back(glm::distance(b.position, s.p));
                tl = std::max(tl, (double)tilt(b));
            }
            std::sort(dr.begin(), dr.end());
            int far = 0;
            for (auto& s : v) far += s.a > 30;
            printf("  %d resting, %d had their back or side to me: %d now within 30 deg (worst %.0f), %d asleep again, "
                   "moved %.2f m at the median, %.2f at most, tilt up to %.0f\n",
                   n, far, ok, worst, slept, dr[dr.size() / 2], dr.back(), tl);
            ck("bodies follow the eyes", far > 5 && ok >= n * .95);
            ck("without rolling off", dr[dr.size() * 9 / 10] < .25);
            ck("and settle again", slept >= n * .9);
            c->m_orbs->m_orbsWatchPlayer = false;
            c->m_orbs->m_orbsReact = true;
            for (auto& b : P.bodies()) EyeBehaviour::lookAhead(E.getEyes(b.owner));
            step(60);
        }
        auto pick = [&](auto pred)
        {
            SoAEntityHandle h{};
            for (auto& b : P.bodies())
                if (rest(b) && dist(b) < 2000 && E.getTag(b.owner) == "orb" && b.radius > .5 && b.radius < 1.2 &&
                    E.getEyes(b.owner).annoyance == 0 && tilt(b) < 5 && pred(b))
                {
                    h = b.owner;
                    break;
                }
            return h;
        };
        auto ahead = [&](SoAEntityHandle h, float d, float side = 0)
        {
            auto& b = B(h);
            auto f = Heading::of(b.orientation);
            f = Heading::rotated(f, side);
            return glm::vec3(b.position.x + f.x * d, 0, b.position.z + f.y * d);
        };
        // stare
        {
            std::set<uint32_t> used;
            int clean = 0, right = 0, bumped = 0;
            for (int k = 0; k < 10 && clean < 4; k++)
            {
                auto h = pick([&](auto& b) { return !used.count(b.owner.index); });
                if (!h.valid()) break;
                used.insert(h.index);
                E.getOrb(h).trip.restTime = 100;
                put(ahead(h, 4));
                const auto p0 = B(h).position;
                int sus = 0;
                float first = -1;
                bool hit = false;
                for (int i = 0; i < 60 * 22 && !hit; i++)
                {
                    step(1);
                    auto& y = E.getEyes(h);
                    hit = y.feelingTime > 0 || E.getOrb(h).trip.mood != OrbMood::Resting ||
                          glm::distance(B(h).position, p0) > .25 || tilt(B(h)) > 20;
                    if (y.mood == EyeMood::Suspicious)
                    {
                        sus++;
                        if (first < 0) first = i / 60.f;
                    }
                }
                if (hit)
                {
                    bumped++;
                    continue;
                }
                clean++;
                bool ok = std::abs(first - 5) < .2 && std::abs(sus / 60.f - 15) < .3;
                right += ok;
                if (!ok) printf("  wrong: from %.1f s for %.1f s\n", first, sus / 60.f);
            }
            printf("  stared at %d in peace: %d suspicious after 5 s, for 15 s (%d more were bumped)\n", clean, right,
                   bumped);
            ck("staring makes it suspicious", clean >= 3 && right == clean);
        }
        // shoves
        {
            std::set<uint32_t> used;
            int clean = 0, right = 0, spoilt = 0;
            for (int k = 0; k < 10 && clean < 2; k++)
            {
                auto h =
                    pick([&](auto& b) { return !used.count(b.owner.index) && E.getEyes(b.owner).feelingTime <= 0; });
                if (!h.valid()) break;
                used.insert(h.index);
                std::string log;
                EyeMood last = EyeMood::Calm;
                bool other = false;
                E.getOrb(h).trip.restTime = 200;
                put(ahead(h, 3));
                const auto p0 = B(h).position;
                auto watch = [&](int n)
                {
                    for (int i = 0; i < n && !other; i++)
                    {
                        auto& b = B(h);
                        float surprise = E.getEyes(h).sinceSurprise;
                        step(1);
                        auto& y = E.getEyes(h);
                        other = (b.startled && !b.shoved) || y.sinceSurprise < surprise ||
                                (y.feelingTime > 0 && y.feelingFrom) || E.getOrb(h).trip.mood != OrbMood::Resting ||
                                glm::distance(B(h).position, p0) > .25 || tilt(B(h)) > 20;
                        if (y.mood != last)
                        {
                            log += std::string(" ") + N[y.mood];
                            last = y.mood;
                        }
                    }
                };
                for (int j = 0; j < 4 && !other; j++)
                {
                    auto& b = B(h);
                    b.startled = b.shoved = true;
                    b.startledFrom = glm::dvec3(c->playerFace());
                    watch(80);
                }
                bool angry = E.getEyes(h).mood == EyeMood::Angry;
                watch(60 * 9);
                bool wary = E.getEyes(h).mood == EyeMood::Suspicious;
                watch(60 * 80);
                if (other)
                {
                    spoilt++;
                    continue;
                }
                clean++;
                bool ok = angry && wary && log.find(" Scared Angry Suspicious") == 0 && E.getEyes(h).annoyance == 0;
                right += ok;
                printf("  shoved four times:%s%s\n", log.c_str(), ok ? "" : " (wrong)");
            }
            printf("  %d of %d reacted as they should (%d more were disturbed by others)\n", right, clean, spoilt);
            ck("scared, then angry, then wary, then forgives", clean >= 1 && right == clean);
        }
        // leaning on one with the real controls
        {
            auto h = pick([](auto& b) { return true; });
            auto& b = B(h);
            put(glm::vec3(b.position.x, 0, b.position.z + b.radius + 1.5f));
            t.setRotation(0, 0, 0);
            float an = -1, sc = -1;
            for (int i = 0; i < 60 * 9; i++)
            {
                auto p = B(h).position;
                t.setRotation(0, glm::degrees(std::atan2(-(p.x - t.pos.x), -(p.z - t.pos.z))), 0);
                in.forward = true;
                c->sMovement(1 / 60.f);
                auto m = E.getEyes(h).mood;
                if (m == EyeMood::Scared && sc < 0) sc = i / 60.f;
                if (m == EyeMood::Angry && an < 0) an = i / 60.f;
            }
            in.forward = false;
            t.velocity = {};
            printf("  pushed along: scared at %.1f s, angry at %.1f s\n", sc, an);
            ck("pushing on and on makes it angry", sc >= 0 && an > sc + 1);
        }
        // landing next to one, a dozen times
        {
            int sN = 0, turned = 0, n = 0, hitN = 0;
            std::set<uint32_t> used;
            int unfair = 0;
            for (int k = 0; k < 24 && n < 12; k++)
            {
                auto h = pick(
                    [&](auto& b)
                    {
                        return !used.count(b.owner.index) && E.getEyes(b.owner).sinceSurprise > 30 &&
                               E.getEyes(b.owner).feelingTime <= 0;
                    });
                if (!h.valid()) break;
                used.insert(h.index);
                auto o = pick([&](auto& b) { return !used.count(b.owner.index); });
                if (!o.valid()) break;
                used.insert(o.index);
                E.getOrb(h).trip.restTime = 100;
                put(ahead(h, 60));
                step(5);
                auto& b = B(h);
                auto r = b.orientation * glm::vec3(1, 0, 0);
                auto& l = B(o);
                P.pushOff(E.getOrb(o).body, {0, 0, 0});
                l.position = l.previous =
                    b.position + glm::dvec3(r) * double(b.radius + l.radius + 1.2) + glm::dvec3(0, 3, 0);
                l.velocity = glm::vec3(0);
                bool s = false, hit = false;
                int fair = -1;
                float a = 999;
                std::string log;
                float vmax = 0, strain = 0;
                int tf = 0, stops = 0;
                bool wt = false;
                for (int i = 0; i < 150; i++)
                {
                    step(1);
                    {
                        auto& q = B(h);
                        bool T = E.getOrb(h).turning;
                        if (T) tf++;
                        if (wt && !T)
                        {
                            stops++;
                            char z[99];
                            snprintf(z, 99, " stop@%d v%.2f", i, glm::length(q.velocity));
                            log += z;
                        }
                        wt = T;
                        strain = std::max(strain, E.getEyes(h).strain);
                    }
                    auto m = E.getEyes(h).mood;
                    s |= m == EyeMood::Surprised;
                    hit |= m == EyeMood::Scared && !s;
                    for (auto& L : P.landings())
                        if (P.bodies()[L.index].owner == o)
                        {
                            if (fair != 1)
                                fair = B(h).asleep &&
                                       glm::distance(B(o).position, B(h).position) < 2.45 + B(o).radius + B(h).radius;
                            char z[99];
                            snprintf(z, 99, " %.1f m/s at %.2f of %.2f, asleep %d %s;", L.speed,
                                     glm::distance(B(o).position, B(h).position), 2.5 + B(o).radius + B(h).radius,
                                     B(h).asleep, N[m]);
                            log += z;
                        }
                    auto& q = B(h);
                    a = std::min(
                        a, std::abs(glm::degrees(Heading::angleTo(
                               Heading::of(q.orientation), Heading::flat(B(o).position) - Heading::flat(q.position)))));
                }
                if (fair != 1 && !s)
                {
                    unfair++;
                    continue;
                }
                n++;
                sN += s;
                turned += a < 30;
                hitN += hit;
                if (!s || a >= 30)
                    printf("  short: closest %.0f deg, turning %d frames, strain %.2f, mood end %s, tilt %.0f;%s\n", a,
                           tf, strain, N[E.getEyes(h).mood], tilt(B(h)), log.c_str());
            }
            printf("  %d landings beside a resting orb: %d surprised, %d hit and scared, %d turned to look (%d more "
                   "landed too far off or woke it first)\n",
                   n, sN, hitN, turned, unfair);
            ck("a landing nearby surprises it, and it turns to look",
               n >= 10 && unfair <= n / 2 && sN + hitN == n && turned >= n * .7);
        }
        // called, then left
        {
            put(glm::vec3(home.x, 0, home.z));
            for (int i = 0; i < 10; i++)
            {
                t.velocity = {};
                g.run(1);
            }
            step(120);
            c->m_orbs->callOrbs(60);
            std::vector<SoAEntityHandle> v;
            for (auto& b : P.bodies())
                if (dist(b) < 60) v.push_back(b.owner);
            step(60 * 2);
            int way = 0;
            for (auto h : v) way += E.getEyes(h).mood == EyeMood::Happy;
            std::set<int> greeted;
            int near12 = 0, glad = 0;
            std::vector<char> was(v.size());
            for (int s = 0; s < 20 * 60; s++)
            {
                for (size_t i = 0; i < v.size(); i++) was[i] = E.getOrb(v[i]).trip.called;
                step(1);
                for (size_t i = 0; i < v.size(); i++)
                {
                    auto& y = E.getEyes(v[i]);
                    if (was[i] && !E.getOrb(v[i]).trip.called && y.fondness > 59.9f &&
                        glm::distance(c->playerFace(), glm::vec3(B(v[i]).position)) < 11.9f)
                    {
                        near12++;
                        glad += y.feeling == EyeMood::Happy && y.feelingTime > 0;
                    }
                }
                for (size_t i = 0; i < v.size(); i++)
                    if (E.getOrb(v[i]).trip.mood == OrbMood::Resting && E.getEyes(v[i]).mood == EyeMood::Happy)
                        greeted.insert(i);
            }
            int done = 0;
            for (auto h : v) done += !E.getOrb(h).trip.called;
            {
                std::map<std::string, int> w;
                for (size_t i = 0; i < v.size(); i++)
                {
                    auto& o = E.getOrb(v[i]);
                    auto& b = B(v[i]);
                    double d = dist(b);
                    if (greeted.count(i))
                    {
                        w["greeted"]++;
                        continue;
                    }
                    bool r = o.trip.mood == OrbMood::Resting;
                    w[std::string(r ? "resting" : "moving") +
                      (d < 6    ? " <6m"
                       : d < 12 ? " <12m"
                                : " far") +
                      (o.trip.called ? " called" : "") +
                      (E.getEyes(v[i]).feelingTime > 0 ? std::string(" ") + N[E.getEyes(v[i]).feeling] : "")]++;
                }
                printf("  after 22 s:");
                for (auto& [k, n] : w) printf(" [%s: %d]", k.c_str(), n);
                puts("");
            }
            int fond = 0;
            for (auto h : v) fond += E.getEyes(h).fondness > 0 && E.getOrb(h).trip.mood == OrbMood::Resting;
            put(glm::vec3(home.x + 45, 0, home.z));
            std::set<int> sad;
            for (int s = 0; s < 60 * 8; s++)
            {
                step(1);
                for (size_t i = 0; i < v.size(); i++)
                    if (E.getEyes(v[i]).mood == EyeMood::Sad) sad.insert(i);
            }
            printf("  called %zu: %d happy on the way, %zu happy to arrive; I left: %zu of %d sad\n", v.size(), way,
                   greeted.size(), sad.size(), fond);
            printf("  %d arrived within 12 m, %d of them happy at once\n", near12, glad);
            ck("happy to be called", way > v.size() * .6 && near12 >= 8 && glad == near12);
            ck("sad to be left", fond > 5 && sad.size() >= fond * .8);
        }
        {
            double e = 0, p = 0;
            for (int i = 0; i < 600; i++)
            {
                sf::Clock q;
                c->updateOrbPhysics(1 / 60.f);
                p += q.restart().asMicroseconds();
                c->updateOrbEyes(1 / 60.f);
                e += q.getElapsedTime().asMicroseconds();
            }
            printf("  per frame: physics %.2f ms, eyes %.3f ms\n", p / 6e5, e / 6e5);
        }
        c.reset();
        ck("no OpenGL errors on any frame", glErrs == 0);
    }
    return failures != 0;
}
