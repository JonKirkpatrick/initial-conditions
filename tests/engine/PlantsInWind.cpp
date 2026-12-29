/**
 * @file PlantsInWind.cpp
 * @brief Grass and rushes in the real game: still without wind, and leaning with it in gusts, on their roots.
 */

#include "Harness.h"
#include "renderer/ShaderLocations.h"

const sf::Vector2u testWindow{960, 540};

int main()
{
    {
        TestGame g;
        auto c = g.camp;
        auto& E = c->m_entityManager;
        if (c->m_played->m_playsCharacter) c->leaveCharacter();

        const auto groupOf = [&](const char* name) -> PlacedProps::PropGroup*
        {
            for (auto& group : c->m_placedProps->m_propGroups) if (group.model == Assets::Instance().getModel(name)) return &group;
            return nullptr;
        };
        auto* grass = groupOf("LongGrass");
        auto* tree = groupOf("OakTree");
        ck("there are grass and trees", grass && tree);
        if (!grass || !tree) return 1;
        auto& player = E.getTransform(c->m_player);
        player.pos = {10418, 60, 9640};
        g.wait(2);
        grass = groupOf("LongGrass"), tree = groupOf("OakTree");
        ck("only the grass bends", !grass->placed.empty() && !tree->placed.empty() && grass->placed[0].stretchAndRise.z > 0 && tree->placed[0].stretchAndRise.z == 0);

        // One plant by itself, drawn from the side with the game's own shader for shadows, which bends like the other
        constexpr int   WIDE = 900, HIGH = 840; // A stem must be a few pixels wide
        constexpr float LEFT = -1.8f, LOW = -.3f, METRES = 3.6f / WIDE;
        GLuint frame = 0, depth = 0;
        glGenFramebuffers(1, &frame), glGenTextures(1, &depth);
        glBindTexture(GL_TEXTURE_2D, depth);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, WIDE, HIGH, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        glBindFramebuffer(GL_FRAMEBUFFER, frame);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
        glDrawBuffer(GL_NONE), glReadBuffer(GL_NONE);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        struct Shape
        {
            std::vector<float> pixels;
            float top = -9;
            /// Middle of what is between two heights, to the right of its roots.
            float middle(float from, float to) const
            {
                double sum = 0, count = 0;
                for (int y = 0; y < HIGH; y++)
                    for (int x = 0; x < WIDE; x++)
                        if (const float h = LOW + (y + .5f) * METRES; h >= from && h < to && pixels[y * WIDE + x] < 1) sum += LEFT + (x + .5f) * METRES, count++;
                return count > 0 ? float(sum / count) : 0;
            }
        };
        const auto shapeOf = [&](const char* name, glm::vec3 at)
        {
            auto* group = groupOf(name);
            group->batch->setInstances({ModelInstance::make(at, glm::quat(1, 0, 0, 0), 1, 1, 0, group->bends)});
            const auto eye = E.getTransform(c->m_camera).pos;
            const glm::mat4 side = glm::ortho(LEFT, LEFT + WIDE * METRES, LOW, LOW + HIGH * METRES, -3.f, 3.f) * glm::translate(glm::mat4(1), glm::vec3(eye.x, eye.y, eye.z) - at);
            glBindFramebuffer(GL_FRAMEBUFFER, frame);
            glViewport(0, 0, WIDE, HIGH);
            glEnable(GL_DEPTH_TEST), glDepthMask(GL_TRUE), glDisable(GL_CULL_FACE);
            glClear(GL_DEPTH_BUFFER_BIT);
            Uniforms::useProgram(c->m_meshShadowProgram);
            glUniformMatrix4fv(Uniforms::ShadowPass::LightViewProj, 1, GL_FALSE, glm::value_ptr(side));
            group->batch->draw();
            Shape shape{std::vector<float>(WIDE * HIGH)};
            glReadPixels(0, 0, WIDE, HIGH, GL_DEPTH_COMPONENT, GL_FLOAT, shape.pixels.data());
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            Uniforms::useProgram(0);
            for (int i = 0; i < WIDE * HIGH; i++) if (shape.pixels[i] < 1) shape.top = std::max(shape.top, LOW + (i / WIDE + .5f) * METRES);
            group->batch->setInstances(group->placed);
            return shape;
        };

        c->m_weather.changesByItself = false;
        const auto blow = [&](glm::vec2 way, float speed) { c->m_windDirection = {way.x, way.y}, c->m_windSpeed = speed, g.run(3); };
        for (const char* name : {"LongGrass", "Bulrushes"})
        {
            const std::string of = std::string(" (") + name + ")";
            const glm::vec3 at(10418, 40, 9640);
            blow({1, 0}, 0);
            const Shape still = shapeOf(name, at);
            const float high = still.top;
            g.wait(.5f);
            ck(("stands still without wind" + of).c_str(), high > .8f && shapeOf(name, at).pixels == still.pixels);

            for (const float speed : {3.f, 10.f})
                for (const float way : {1.f, -1.f})
                {
                    // Over four seconds, and at places some metres apart
                    blow({way, 0}, speed);
                    float least = 99, most = -99, sum = 0, roots = 0, lowest = 99;
                    int   count = 0;
                    for (sf::Clock k; k.getElapsedTime().asSeconds() < 4; g.run(4))
                    {
                        const Shape shape = shapeOf(name, at + glm::vec3(9.f * (count % 5), 0, 7.f * (count % 3)));
                        const float leans = way * (shape.middle(.55f * shape.top, 9) - still.middle(.55f * high, 9));
                        least = std::min(least, leans), most = std::max(most, leans), sum += leans, count++;
                        roots = std::max(roots, std::abs(shape.middle(-.1f, .04f) - still.middle(-.1f, .04f)));
                        lowest = std::min(lowest, shape.top);
                    }
                    printf("  %s, %.0f m/s: its upper half leans %.2f m, from %.2f to %.2f, roots move %.3f, top from %.2f down to %.2f m\n", name, speed, sum / count, least, most, roots, high, lowest);
                    const std::string at = " in " + std::to_string(int(speed)) + " m/s to the " + (way > 0 ? "right" : "left") + of;
                    ck(("leans with the wind" + at).c_str(), least > 0 && sum / count > (speed > 5 ? .12f : .02f));
                    ck(("more in a gust than in a lull" + at).c_str(), most > 1.4f * least);
                    ck(("stays on its roots" + at).c_str(), roots < .03f);
                    ck(("does not lie flat" + at).c_str(), lowest > .35f * high && lowest <= high + .05f);
                }
        }
        blow({1, 0}, 5);
        const Shape tree1 = shapeOf("MountainAsh", {10418, 40, 9640});
        g.wait(.5f);
        ck("a tree stands still", tree1.pixels == shapeOf("MountainAsh", {10418, 40, 9640}).pixels);
        glDeleteFramebuffers(1, &frame), glDeleteTextures(1, &depth);
        ck("no OpenGL errors", glErrs == 0);
    }
    return failures != 0;
}
