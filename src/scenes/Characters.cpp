#include "scenes/Characters.h"
#include "core/ToGlm.h"
#include "environment/CollisionWorld.h"
#include "environment/Heading.h"
#include "environment/Land.h"

#include <vector>

namespace {

constexpr const char* TAG = "character";

} // namespace

Characters::Characters(EntityManager& entities, const Land& land, const CollisionWorld& collision)
    : m_entityManager(entities), m_land(land), m_collision(collision)
{
    m_physics.platform = [this](const glm::vec3& centre) -> std::optional<BallPhysics::Ground>
    {
        const auto deck = m_land.deckBelow(centre);
        if (!deck) return std::nullopt;
        return BallPhysics::Ground{ deck->height, deck->normal };
    };
}

SoAEntityHandle Characters::add(int kind, float radius, const sf::Vector3f& feet, glm::vec2 ahead)
{
    CTransform3D t(feet + sf::Vector3f(0.0f, radius, 0.0f));
    t.setOrientation(Heading::facing(ahead));

    CBall ball;
    ball.radius = radius;
    ball.kind   = kind;

    const SoAEntityHandle character = m_entityManager.addEntity(TAG);
    m_entityManager.addTransform(character, t);
    m_entityManager.addBall(character, ball);
    m_entityManager.addEyes(character, CEyes());
    return character;
}

void Characters::remove(SoAEntityHandle character)
{
    leavePhysics(character);
    m_entityManager.destroyEntity(character);
}

void Characters::joinPhysics(SoAEntityHandle character)
{
    auto& t    = m_entityManager.getTransform(character);
    auto& ball = m_entityManager.getBall(character);

    constexpr float WEIGHT = 3.0f; // Of a ball of 1 m radius
    BallBody body;
    body.owner       = character;
    body.position    = { t.pos.x, t.pos.y, t.pos.z };
    body.velocity    = toGLMVec3(t.velocity);
    body.orientation = t.orientation();
    body.radius      = ball.radius;
    body.inverseMass = 1.0f / (WEIGHT * ball.radius * ball.radius);
    ball.body  = m_physics.add(body);
    t.velocity = { 0.0f, 0.0f, 0.0f }; // The physics keeps its own from here on
}

void Characters::leavePhysics(SoAEntityHandle character)
{
    const int index = m_entityManager.getBall(character).body;
    if (index < 0) return;
    m_entityManager.getBall(character).body = -1;
    m_physics.remove(index);

    // The last one took over its index
    const std::vector<BallBody>& bodies = m_physics.bodies();
    if (index < static_cast<int>(bodies.size())) m_entityManager.getBall(bodies[index].owner).body = index;
}

void Characters::update(float dt, const std::optional<SoAEntityHandle>& rider)
{
    for (const SoAEntityHandle character : m_entityManager.getEntities(TAG))
    {
        if (rider && character == *rider) continue;
        const auto& t = m_entityManager.getTransform(character);
        // Without its terrain it would fall to height 0
        if (m_entityManager.getBall(character).body < 0 && m_land.isLoaded(t.pos.x, t.pos.z)) joinPhysics(character);
    }

    const BallPhysics::GroundQuery ground = [this](float x, float z) -> BallPhysics::Ground
    {
        return { m_land.heightAt(x, z), toGLMVec3(m_land.normalAt(x, z)) };
    };
    const BallPhysics::Water water{
        .at = [this](float x, float z) { return m_land.seaAt(x, z); },
        .highest = m_land.highestSea(),
        .stillAt = [this](float x, float z) { return m_land.stillWaterAt(x, z); } };
    m_physics.update(dt, ground, m_collision, &water);

    const std::vector<BallBody>& bodies = m_physics.bodies();
    for (int i = 0; i < static_cast<int>(bodies.size()); ++i)
    {
        const glm::dvec3 p = m_physics.drawPosition(i);
        auto& t = m_entityManager.getTransform(bodies[i].owner);
        t.pos = sf::Vector3f(float(p.x), float(p.y), float(p.z));
        t.setOrientation(m_physics.drawOrientation(i));
    }
}

void Characters::updateEyes(float dt, const EyesView& view)
{
    for (const BallBody& body : m_physics.bodies())
    {
        CEyes& eyes = m_entityManager.getEyes(body.owner);
        view.direct(body, eyes);
        if (const auto face = view.face(body.owner)) m_eyeBehaviour.update(eyes, face->position, face->rotation, view.daylight, dt);
    }
}
