/**
 * @file NewGame.cpp
 * @brief Leaving a game and starting a new one, a few times over: nothing breaks, and nothing stays behind on the graphics card.
 */

#include "Harness.h"

const sf::Vector2u testWindow{1280, 720};

int main()
{
    {
        TestGame g;
        g.wait(1);
        struct Left
        {
            int textures = 0, buffers = 0, framebuffers = 0, vertexArrays = 0, programs = 0;
        };
        const auto count = []
        {
            Left n;
            for (GLuint i = 1; i < 20000; ++i)
                n.textures += glIsTexture(i), n.buffers += glIsBuffer(i), n.framebuffers += glIsFramebuffer(i), n.vertexArrays += glIsVertexArray(i), n.programs += glIsProgram(i);
            return n;
        };
        const auto newGame = [&]
        {
            std::weak_ptr<Scene_IC_Camp> old = g.camp;
            g.camp.reset();
            g.act(InputAction::Quit);
            g.run(5);
            g.changeScene("CAMP", std::make_shared<Scene_IC_Camp>(g, "open_world.txt"), false, true);
            g.camp = std::dynamic_pointer_cast<Scene_IC_Camp>(g.currentScene());
            g.run(30);
            ck("the old game is gone", old.expired());
        };
        std::vector<Left> counts;
        for (int i = 0; i < 3; ++i)
        {
            newGame();
            counts.push_back(count());
            const auto& n = counts.back();
            printf("  %d textures, %d buffers, %d framebuffers, %d vertex arrays, %d programs\n", n.textures, n.buffers, n.framebuffers, n.vertexArrays, n.programs);
            g.snap("new_game_" + std::to_string(i));
            ck("no OpenGL errors", glErrs == 0);
            const auto from = g.camp->m_entityManager.getTransform(g.camp->m_player).pos;
            g.camp->m_entityManager.getInput(g.camp->m_player).forward = true;
            g.wait(1);
            const auto to = g.camp->m_entityManager.getTransform(g.camp->m_player).pos;
            ck("one can walk there", std::hypot(to.x - from.x, to.z - from.z) > 2);
        }
        const Left &a = counts[1], &b = counts[2];
        ck("no textures stay behind", a.textures == b.textures);
        ck("no buffers stay behind", a.buffers == b.buffers);
        ck("no framebuffers stay behind", a.framebuffers == b.framebuffers);
        ck("no vertex arrays stay behind", a.vertexArrays == b.vertexArrays);
        ck("no programs stay behind", a.programs == b.programs);
    }
    return failures ? 1 : 0;
}
