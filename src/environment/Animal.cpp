#include "environment/Animal.h"
#include "environment/Heading.h"
#include "environment/Limbs.h"

#include <algorithm>
#include <cmath>

using namespace Limbs;

Animal::Animal(const Habits& habits, const glm::vec3& neck, glm::vec2 place, glm::vec2 heading, std::uint32_t seed, const World& world)
    : habits(habits), m_rng(seed), m_position(place.x, world.height(place.x, place.y), place.y), m_yaw(yawOf(heading)), m_home(place), m_neck(neck)
{
    m_wantedYaw = m_yaw;
    m_age       = random(0.0f, 100.0f);
    m_wait      = random(0.5f, 7.0f);
}

glm::vec2 Animal::heading() const { return { -std::sin(m_yaw), -std::cos(m_yaw) }; }

glm::vec3 Animal::onHead(const glm::vec3& point) const
{
    return head().position + head().rotation * (point - m_neck);
}

float Animal::random(float low, float high) { return std::uniform_real_distribution<float>(low, high)(m_rng); }

// -------------------------------------------------------------------------
// What it wants
// -------------------------------------------------------------------------

void Animal::goTo(glm::vec2 place)
{
    m_goal  = place;
    m_doing = Doing::Going;
    m_tries = 0.0f;
}

bool Animal::isGood(glm::vec2 place, const World& world) const
{
    constexpr float DRY = 0.4f, STEEPEST = 0.8f; // Metres above the sea, metres up per metre
    const float height = world.height(place.x, place.y);
    if (height < world.waterAt(place) + DRY) return false;
    const float away = glm::distance(place, Heading::flat(m_position));
    return std::abs(height - m_position.y) < STEEPEST * std::max(away, 0.5f);
}

void Animal::wander(const World& world)
{
    for (int i = 0; i < 8; ++i)
    {
        const float     way   = random(-glm::pi<float>(), glm::pi<float>());
        const glm::vec2 place = Heading::flat(m_position) + glm::vec2(std::cos(way), std::sin(way)) * random(habits.nearest, habits.furthest);
        if (glm::distance(place, m_home) > habits.roams || !isGood(place, world)) continue;
        goTo(place);
        return;
    }
}

void Animal::think(const World& world, float dt)
{
    m_wait -= dt;
    const glm::vec2 here = Heading::flat(m_position);
    const float     danger = world.threat && std::abs(world.threat->y - m_position.y) < 6.0f
        ? glm::distance(Heading::flat(*world.threat), here) : 1.0e9f;

    if (danger < habits.scares) m_doing = Doing::Fleeing;
    switch (m_doing)
    {
    case Doing::Fleeing:
    {
        if (danger > habits.safe)
        {
            m_doing = Doing::Watching;
            m_wait  = random(3.0f, 6.0f);
            m_home  = here; // It has had enough of the old one
            break;
        }
        // Away, but never straight for long
        m_dodgeTime -= dt;
        if (m_dodgeTime <= 0.0f)
        {
            m_dodge     = random(0.15f, 0.7f) * (m_dodge > 0.0f ? -1.0f : 1.0f);
            m_dodgeTime = random(0.5f, 1.2f);
        }
        const glm::vec2 from = here - Heading::flat(*world.threat);
        const glm::vec2 away = glm::length(from) > 0.01f ? glm::normalize(from) : heading();
        // Round the water and cliffs, by the smallest turn that will do
        constexpr float FEELER = 4.0f; // Metres
        glm::vec2 way = Heading::rotated(away, m_dodge);
        for (const float turn : { 0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.5f, -1.5f, 2.0f, -2.0f })
        {
            way = Heading::rotated(away, m_dodge + turn);
            if (isGood(here + way * FEELER, world)) break;
        }
        m_wantedYaw = yawOf(way);
        break;
    }
    case Doing::Going:
    {
        m_tries += dt;
        const float left = glm::distance(m_goal, here);
        constexpr float LONGEST = 30.0f; // Seconds
        if (left < m_arrives || m_tries > LONGEST || !isGood(here + heading() * 1.2f, world))
        {
            m_doing = random(0.0f, 1.0f) < habits.grazes ? Doing::Grazing : Doing::Resting;
            m_wait  = random(3.0f, 11.0f);
            break;
        }
        m_wantedYaw = yawOf(m_goal - here);
        break;
    }
    case Doing::Watching:
        if (danger > habits.notices && m_wait <= 0.0f) m_doing = Doing::Resting, m_wait = random(1.0f, 4.0f);
        break;
    case Doing::Flying: break;
    case Doing::Resting:
    case Doing::Grazing:
        if (danger < habits.notices)
        {
            m_doing = Doing::Watching;
            m_wait  = random(2.0f, 5.0f);
        }
        else if (m_wait <= 0.0f)
        {
            m_wait = random(3.0f, 9.0f);
            if (random(0.0f, 1.0f) < 0.65f) wander(world);
            else m_doing = m_doing == Doing::Resting && random(0.0f, 1.0f) < 1.3f * habits.grazes ? Doing::Grazing : Doing::Resting;
        }
        break;
    }
}
