#include "scenes/Scene.h"
#include "core/GameEngine.h"

Scene::Scene(GameEngine& gameEngine)
    : m_game(gameEngine)
{
}

size_t Scene::width() const
{
    return m_game.window().getSize().x;
}

size_t Scene::height() const
{
    return m_game.window().getSize().y;
}

std::string_view Scene::actionFor(const Input& input) const
{
    const auto it = m_actions.find(input);
    return it == m_actions.end() ? std::string_view{} : std::string_view(it->second);
}

void Scene::doAction(const Action& action)
{
    if (action.name() == "NONE") { return; }

    sDoAction(action);
}

void Scene::simulate(const size_t frames)
{
    for (size_t i = 0; i < frames; i++)
    {
        update();
    }
}
