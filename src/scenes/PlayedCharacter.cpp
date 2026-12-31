#include "scenes/PlayedCharacter.h"
#include "audio/AudioManager.h"
#include "core/Assets.h"
#include "core/ToGlm.h"
#include "ecs/EntityManager.hpp"
#include "environment/CollisionWorld.h"
#include "environment/Heading.h"
#include "environment/Land.h"
#include "scenes/Characters.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

PlayedCharacter::PlayedCharacter(EntityManager& entities, const Land& land, const CollisionWorld& collision, Characters& characters,
                                 const SoAEntityHandle& player, const SoAEntityHandle& camera, int kind)
    : m_entityManager(entities), m_land(land), m_collision(collision), m_characters(characters), m_player(player), m_camera(camera)
    , m_characterKind(kind)
{
}

void PlayedCharacter::playAs(SoAEntityHandle character, int kind, const CharacterControl::Settings& moves)
{
    m_character      = character;
    m_characterKind  = kind;
    m_playsCharacter = true;

    const glm::quat orientation = m_entityManager.getTransform(character).orientation();
    const glm::vec2 ahead       = Heading::of(orientation);
    m_characterControl.settings = moves;
    m_characterControl.reset(ahead);
    m_lampYaw   = std::atan2(-ahead.x, -ahead.y);
    m_lampSlope = m_soaring = 0.0f;
}

void PlayedCharacter::leaveCharacter()
{
    auto& player = m_entityManager.getTransform(m_player);
    player.pos.y = std::max(player.pos.y, m_land.floorAt(player.pos.x, player.pos.y, player.pos.z));
    m_playsCharacter = false;

    m_characters.remove(m_character);
}

void PlayedCharacter::steerCharacter(const CInput& input, float turn, float dt)
{
    const int index = m_entityManager.getBall(m_character).body;
    if (index < 0) return; // Its terrain has not loaded yet

    // Either the player looks round it, and it goes where they push. Or the same as on foot: the mouse turns the character, and the keys move it ahead, back or to either side
    const glm::vec2 faced = m_characterControl.heading();
    const bool      orbits = m_followCamera.orbits;
    const glm::vec2 ahead  = orbits ? m_followCamera.ahead() : glm::normalize(faced * std::cos(turn) + glm::vec2(-faced.y, faced.x) * std::sin(turn));
    const glm::vec2 right(-ahead.y, ahead.x);
    const sf::Vector2f course = input.course();
    glm::vec2 way = ahead * course.y + right * course.x;
    if (glm::length(way) > 1.0f) way = glm::normalize(way);

    const glm::dvec3 place = m_characters.physics().bodies()[index].position;
    const float x = static_cast<float>(place.x), z = static_cast<float>(place.z);
    const CharacterControl::Wish wish{ .way = way, .jump = input.jump, .roll = input.special, .facing = orbits ? glm::vec2(0.0f) : ahead,
                                       .run = input.runs(), .crouch = input.crouch };
    m_characterControl.update(m_characters.physics(), index, wish, m_land.floorNormalAt(x, static_cast<float>(place.y), z), m_land.seaAt(x, z), dt);

    // It takes a while, so that a short leap does not bother the camera
    constexpr float SOARING = 0.8f; // Per second
    m_soaring = std::clamp(m_soaring + (m_characterControl.isGliding() ? dt : -2.0f * dt) * SOARING, 0.0f, 1.0f);

    if (m_characterControl.hasHopped())
    {
        constexpr float VOLUME = 22.0f;
        m_hopsLeft = !m_hopsLeft;
        AudioManager::Instance().sfx.playSound(Assets::Instance().getSound(m_hopsLeft ? "FootLeft" : "FootRight"), VOLUME);
    }
}

float PlayedCharacter::depth() const
{
    if (!m_playsCharacter || !m_characterControl.isDiving()) return 0.0f;
    const sf::Vector3f& place = m_entityManager.getTransform(m_character).pos;
    return std::max(m_land.seaAt(place.x, place.z).height - place.y, 0.0f);
}

void PlayedCharacter::hearSteps(const std::vector<Figure::Step>& steps) const
{
    constexpr float VOLUME = 16.0f; // Of the hardest
    for (const Figure::Step& step : steps)
        AudioManager::Instance().sfx.playSound(Assets::Instance().getSound(step.isLeft ? "FootLeft" : "FootRight"), VOLUME * step.force);
}

void PlayedCharacter::followCharacter()
{
    const auto& ball  = m_entityManager.getBall(m_character);
    const auto& body = m_entityManager.getTransform(m_character);
    auto&       t    = m_entityManager.getTransform(m_player);
    t.pos = body.pos - sf::Vector3f(0.0f, ball.radius, 0.0f);
    if (ball.body >= 0)
    {
        const glm::vec3& velocity = m_characters.physics().bodies()[ball.body].velocity;
        t.velocity = { velocity.x, velocity.y, velocity.z };
    }
    t.setOrientation(Heading::facing(m_characterControl.heading()));
}

FollowCamera::Subject PlayedCharacter::characterSubject() const
{
    const sf::Vector3f& place = m_entityManager.getTransform(m_character).pos;
    const int           index = m_entityManager.getBall(m_character).body;

    FollowCamera::Subject subject{ .position = { place.x, place.y, place.z }, .velocity = glm::vec3(0.0f) };
    subject.heading = m_characterControl.heading();
    if (index >= 0)
    {
        const BallBody& body = m_characters.physics().bodies()[index];
        subject.velocity  = body.velocity;
        subject.supported = body.supported || m_characterControl.isSwimming();
        constexpr float SLOW = 5.0f; // Metres per second
        subject.flying    = glm::smoothstep(0.0f, 1.0f, m_soaring);
        subject.climb     = std::atan2(body.velocity.y, std::max(glm::length(Heading::flat(body.velocity)), SLOW));
    }
    return subject;
}

void PlayedCharacter::updateFollowCamera(float dt, const FollowCamera::Subject& subject, const FollowCamera::Subject& filmed, const Camera::Lens& lens)
{
    m_followCamera.update(filmed, {
        .floor = [&](float x, float z)
        {
            const float land = m_land.cameraFloorAt(x, z, glm::vec3(subject.position));
            return land > m_land.highestWaterAt(x, z) ? land : glm::mix(std::max(land, m_land.seaAt(x, z).height), land, subject.under);
        },
        .isSolid = [&](const glm::vec3& centre, float radius)
        {
            bool touches = false;
            m_collision.forEachPropContact(centre, radius, [&](const glm::vec3&, float, float) { touches = true; });
            return touches;
        },
        .surface = [&](float x, float z) { return m_land.seaAt(x, z).height; } }, dt);

    auto& camera = m_entityManager.getTransform(m_camera);
    const glm::vec3 position = m_followCamera.position();
    camera.pos = { position.x, position.y, position.z };
    camera.setOrientation(m_followCamera.orientation());

    auto& view = m_entityManager.getCamera(m_camera);
    constexpr float CLOSEST = 0.08f; // Metres
    view.nearPlane = std::clamp(m_followCamera.nearestSight(), CLOSEST, std::max(lens.nearPlane, CLOSEST));

    // The headlamp points where the character really faces, which lags behind where it is told to look.
    // In a roll its face tumbles, so there the lamp points where it would look
    constexpr float LAMP_TURN = 20.0f, LAMP_TILT = 5.0f; // Per second
    constexpr float UPRIGHT = 0.7f;                      // Height of its up direction
    const glm::quat attitude = m_entityManager.getTransform(m_character).orientation();
    const bool      upright  = !m_characterControl.isRolling() && (attitude * glm::vec3(0.0f, 1.0f, 0.0f)).y > UPRIGHT;
    const glm::vec2 heading  = upright ? Heading::of(attitude) : subject.heading;
    const sf::Vector3f& place   = m_entityManager.getTransform(m_player).pos;
    const glm::vec3     normal  = m_land.floorNormalAt(place.x, place.y, place.z);
    const float land  = place.y > m_land.stillWaterAt(place.x, place.z) ? -(normal.x * heading.x + normal.z * heading.y) / std::max(normal.y, 0.3f) : 0.0f;
    const float slope = glm::mix(land, std::tan(subject.climb), subject.flying);
    const float left  = std::remainder(std::atan2(-heading.x, -heading.y) - m_lampYaw, 2.0f * glm::pi<float>());
    m_lampYaw   += left * (1.0f - std::exp(-LAMP_TURN * dt));
    m_lampSlope += (slope - m_lampSlope) * (1.0f - std::exp(-LAMP_TILT * dt));

    // Opens up a little with speed
    constexpr float WIDER = 0.14f, FAST = 18.0f; // Radians, metres per second
    const float wide = lens.fovY + WIDER * std::min(std::hypot(subject.velocity.x, subject.velocity.z) / FAST, 1.0f);
    constexpr float FOCUSED = 0.8f; // Share of the angle
    const float wanted = m_followCamera.focuses ? wide * FOCUSED : wide;
    view.fovY += (wanted - view.fovY) * (1.0f - std::exp(-4.0f * dt));
}

glm::vec3 PlayedCharacter::lampPlace() const
{
    constexpr float ABOVE = 0.1f; // Metres
    return toGLMVec3(m_entityManager.getTransform(m_player).pos) + glm::vec3(0.0f, Characters::HEIGHT + ABOVE, 0.0f);
}

glm::vec3 PlayedCharacter::lampBeam() const
{
    constexpr float DOWN = 0.1f; // Metres per metre
    return glm::normalize(glm::vec3(-std::sin(m_lampYaw), m_lampSlope - DOWN, -std::cos(m_lampYaw)));
}
