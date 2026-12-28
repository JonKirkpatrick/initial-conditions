/**
 * @file WeatherRules.cpp
 * @brief Weather changes slowly, and stays in range.
 */

#include "environment/Weather.h"
#include <cstdio>
#include <map>
#include <cmath>
int bad = 0;

void ck(const char* n, bool b)
{
    printf("%s  %s\n", b ? "PASS" : "FAIL", n);
    bad += !b;
}

int main()
{
    float worstW = 0, worstC = 0, worstA = 0;
    bool in = true, finite = true;
    std::map<int, double> t;
    double total = 0;
    int turns = 0;
    float minHold = 1e9;
    for (unsigned s = 0; s < 200; s++)
    {
        Weather w(s);
        Weather::Now n;
        auto l = n;
        int k = 1;
        w.update(1 / 60.f, n);
        k = w.kind();
        float held = 0;
        bool was = false;
        for (int i = 0; i < 4 * 3600 * 4; i++)
        {
            float dt = .25f;
            w.update(dt, n);
            worstW = std::max(worstW, std::abs(n.windSpeed - l.windSpeed) / dt);
            worstC = std::max(worstC, std::abs(n.cloudCover - l.cloudCover) / dt);
            worstA = std::max(worstA, std::acos(std::min(1.f, glm::dot(n.windDirection, l.windDirection))) / dt);
            l = n;
            in = in && n.windSpeed >= .5f - 1e-3 && n.windSpeed <= 10.001f && n.cloudCover >= 0 && n.cloudCover <= 1;
            finite = finite && std::isfinite(n.windSpeed) && std::abs(glm::length(n.windDirection) - 1) < 1e-4;
            t[w.kind()] += dt;
            total += dt;
            if (w.isTurning() && !was)
            {
                turns++;
                minHold = std::min(minHold, held);
            }
            held = w.isTurning() ? 0 : held + dt;
            was = w.isTurning();
        }
    }
    printf("  fastest change: wind %.3f m/s, clouds %.4f, direction %.2f deg, each per second\n", worstW, worstC,
           worstA * 57.3);
    printf("  a change every %.1f minutes\n", total / turns / 60);
    for (auto& [k, v] : t) printf("  %-15s %.0f%%\n", Weather::KINDS[k].name, 100 * v / total);
    ck("always in range", in && finite);
    ck("no sudden changes", worstW < .2 && worstC < .02 && worstA * 57.3 < 3);
    ck(
        "every kind comes round", t.size() == 6 &&
                                      [&]
                                      {
                                          for (auto& [k, v] : t)
                                              if (v / total < .05 || v / total > .4) return false;
                                          return true;
                                      }());
    ck("holds between changes", minHold > 140);
    {
        Weather w(1);
        Weather::Now n;
        w.update(.1f, n);
        for (int i = 0; i < 3000; i++) w.update(.1f, n);
        n.windSpeed = 9;
        n.cloudCover = .9f;
        auto want = n;
        for (int i = 0; i < 1400; i++) w.update(.1f, n);
        ck("sliders win, and stay for over two minutes", n == want && w.kind() == 5);
    }
    {
        Weather w(1);
        w.changesByItself = false;
        Weather::Now n;
        auto want = n;
        for (int i = 0; i < 40000; i++) w.update(.1f, n);
        ck("fixed stays fixed", n == want);
        w.headFor(5, 20);
        for (int i = 0; i < 210; i++) w.update(.1f, n);
        ck("but can be told", n.windSpeed >= 8.5f && !w.isTurning());
        auto g = n;
        for (int i = 0; i < 40000; i++) w.update(.1f, n);
        ck("and then stays again", n == g);
    }
    {
        Weather a(5), b(5);
        Weather::Now x, y;
        for (int i = 0; i < 40000; i++)
        {
            a.update(.1f, x);
            b.update(.1f, y);
        }
        ck("same seed, same weather", x == y);
    }
    return bad != 0;
}
