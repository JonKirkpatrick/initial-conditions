/**
 * @file TileEdges.cpp
 * @brief The ground goes on without a step from one terrain tile to the next.
 */

#include "Harness.h"

const sf::Vector2u testWindow{640, 360};

int main()
{
    {
        TestGame g;
        auto     c = g.camp;
        const auto player = c->m_entityManager.getTransform(c->m_player).pos;
        const float TILE = 1024;
        const glm::vec2 middle(glm::round(glm::vec2(player.x, player.z) / TILE));

        float step = 0, corner = 0, turn = 0, between = 0;
        for (int i = -2; i <= 2; i++)
            for (float along = -2000; along < 2000; along += 1.7f)
                for (const bool across : {false, true})
                {
                    const auto at = [&](float past) { return across ? glm::vec2((middle.x + i) * TILE + past, middle.y * TILE + along) : glm::vec2(middle.x * TILE + along, (middle.y + i) * TILE + past); };
                    const auto height = [&](float past) { const auto p = at(past); return c->heightAt(p.x, p.y); };
                    step = std::max(step, std::abs(height(-.005f) - height(.005f)));

                    // The last four metres are a straight slope, from the last height of one tile to the first of the next
                    between = std::max(between, std::abs(height(-2) - (height(-4) + height(0)) / 2));
                    const auto p = at(-2);
                    const auto n = c->normalAt(p.x, p.y);
                    const glm::vec3 normal(n.x, n.y, n.z);
                    const float slope = -(across ? normal.x : normal.z) / normal.y;
                    turn = std::max(turn, std::abs(slope - (height(0) - height(-4)) / 4));
                }
        for (int x = -2; x <= 2; x++)
            for (int z = -2; z <= 2; z++)
            {
                const glm::vec2 p = (middle + glm::vec2(x, z)) * TILE;
                corner = std::max(corner, std::abs(c->heightAt(p.x - .005f, p.y - .005f) - c->heightAt(p.x + .005f, p.y + .005f)));
            }
        printf("  the largest step is %.3f m, %.3f at a corner; %.3f m off halfway, slopes differ by %.3f\n", step, corner, between, turn);
        ck("there is no step between two tiles", step < .05f);
        ck("nor where four of them meet", corner < .05f);
        ck("the ground slopes evenly up to the edge", between < .02f);
        ck("and its normal agrees", turn < .02f);
        ck("no OpenGL errors", glErrs == 0);
    }
    return failures != 0;
}
