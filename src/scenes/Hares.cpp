#include "scenes/Hares.h"
#include "core/Assets.h"
#include "environment/CollisionWorld.h"
#include "environment/Heading.h"
#include "environment/Land.h"
#include "renderer/ShaderLocations.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <iostream>

namespace {

constexpr float EYE_RADIUS  = 0.082f; // Metres, as in tools/blender/animals.py
constexpr float EYE_OUTWARD = 0.55f;  // Radians each eye faces away from the way ahead
constexpr float EYES_SEEN   = 150.0f; // Metres
constexpr float SIMPLER     = 35.0f;  // Metres beyond which the simpler version will do
const     glm::vec3 LIDS(0.890f, 0.843f, 0.773f); // As the fur around the eyes

} // namespace

Hares::Hares(const Land& land, const CollisionWorld& collision)
    : m_land(land), m_collision(collision), m_model(Assets::Instance().getModel("Hare"))
    , m_species(std::max(Assets::Instance().getSpeciesId("Hare"), 0)), m_eyeProgram(Assets::Instance().getGLProgram("AnimalEye"))
{
    if (m_model == nullptr) return;
    m_frame = Hare::Frame::of(*m_model);
    m_herd  = std::make_unique<ModelHerd>(*m_model);
    for (const ModelNode& node : m_model->nodes())
    {
        const auto part = std::ranges::find_if(Hare::PART_NAMES, [&](const char* name) { return node.name == name; });
        m_parts.push_back(part != Hare::PART_NAMES.end() ? static_cast<int>(part - Hare::PART_NAMES.begin()) : -1);
    }
    buildEyeball();
}

Hares::~Hares()
{
    glDeleteVertexArrays(1, &m_eyeVAO);
    glDeleteBuffers(1, &m_eyeVBO);
    glDeleteBuffers(1, &m_eyeEBO);
}

void Hares::buildEyeball()
{
    constexpr int ROUND = 20, DOWN = 12;
    std::vector<glm::vec3>    points;
    std::vector<unsigned int> indices;
    for (int row = 0; row <= DOWN; ++row)
    {
        const float slope = glm::pi<float>() * static_cast<float>(row) / DOWN;
        for (int i = 0; i <= ROUND; ++i)
        {
            const float around = glm::two_pi<float>() * static_cast<float>(i) / ROUND;
            points.emplace_back(std::sin(slope) * std::cos(around), std::sin(slope) * std::sin(around), std::cos(slope));
            if (row == DOWN || i == ROUND) continue;
            const unsigned int a = row * (ROUND + 1) + i, b = a + ROUND + 1;
            indices.insert(indices.end(), { a, b, a + 1, a + 1, b, b + 1 });
        }
    }
    m_eyeIndexCount = static_cast<GLsizei>(indices.size());

    glGenVertexArrays(1, &m_eyeVAO);
    glGenBuffers(1, &m_eyeVBO);
    glGenBuffers(1, &m_eyeEBO);
    glBindVertexArray(m_eyeVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_eyeVBO);
    glBufferData(GL_ARRAY_BUFFER, points.size() * sizeof(glm::vec3), points.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
    glEnableVertexAttribArray(0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_eyeEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);
    m_eyeInstances.attachToBoundVertexArray();
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

// -------------------------------------------------------------------------
// Coming into the world
// -------------------------------------------------------------------------

void Hares::add(glm::vec2 place, glm::vec2 heading)
{
    if (m_model == nullptr) return;
    m_hares.push_back({ Hare(m_frame, place, heading, m_rng(), worldFor(nullptr)), CEyes() });
}

void Hares::scatter(int count, glm::vec2 centre)
{
    constexpr int TRIES = 40; // To find a good place
    for (int i = 0; i < count; ++i) m_waiting.push_back({ centre, TRIES });
}

void Hares::placeWaiting()
{
    std::erase_if(m_waiting, [this](Waiting& waiting)
    {
        constexpr float NEAREST = 14.0f, FURTHEST = 70.0f; // Metres
        constexpr float DRY = 1.0f, LEVEL = 0.9f, ROOM = 0.6f; // Metres above the sea, height of the normal, metres
        if (!m_land.isLoaded(waiting.centre.x, waiting.centre.y)) return false;
        std::uniform_real_distribution<float> way(0.0f, glm::two_pi<float>()), away(NEAREST, FURTHEST);
        while (waiting.tries-- > 0)
        {
            const float     angle  = way(m_rng);
            const glm::vec2 place  = waiting.centre + away(m_rng) * glm::vec2(std::cos(angle), std::sin(angle));
            if (!m_land.isLoaded(place.x, place.y)) continue;
            const float height = m_land.heightAt(place.x, place.y);
            if (height < m_land.seaLevel() + DRY || m_land.normalAt(place.x, place.y).y < LEVEL) continue;
            bool blocked = false;
            m_collision.forEachPropContact({ place.x, height + ROOM, place.y }, ROOM, [&](const glm::vec3&, float, float) { blocked = true; });
            if (blocked) continue;
            const float turn = way(m_rng);
            add(place, { std::cos(turn), std::sin(turn) });
            return true;
        }
        std::cerr << "There is no room for a hare near " << waiting.centre.x << ", " << waiting.centre.y << std::endl;
        return true;
    });
}

void Hares::drop(int count, glm::vec2 place, glm::vec2 ahead)
{
    constexpr float DISTANCE = 8.0f, SPACING = 1.8f; // Metres
    const int       wide = std::max(static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count) * 1.5f))), 1);
    const glm::vec2 right(-ahead.y, ahead.x);
    for (int i = 0; i < count; ++i)
    {
        const float across = static_cast<float>(i % wide) - 0.5f * static_cast<float>(std::min(wide, count) - 1);
        add(place + ahead * (DISTANCE + SPACING * static_cast<float>(i / wide)) + right * (SPACING * across), -ahead);
    }
}

// -------------------------------------------------------------------------
// Living there
// -------------------------------------------------------------------------

Hare::World Hares::worldFor(const Hare* hare) const
{
    Hare::World world;
    world.seaLevel = m_land.seaLevel();
    if (hare == nullptr)
    {
        world.height = [this](float x, float z) { return m_land.heightAt(x, z); };
        return world;
    }
    // Bridges and boulders carry it, as they do everyone
    world.height = [this, hare](float x, float z) { return m_land.floorAt(x, hare->position().y, z); };
    world.slide  = [this, hare](glm::vec2 from, glm::vec2 to, float dt)
    {
        const float feet = hare->position().y;
        const CollisionWorld::Body body{ .radius = Hare::RADIUS, .feet = feet + 0.1f, .head = feet + Hare::HEIGHT };
        glm::vec3 velocity(0.0f);
        const sf::Vector2f end = m_collision.slide({ from.x, from.y }, { to.x, to.y }, dt, body, velocity);
        return glm::vec2(end.x, end.y);
    };
    return world;
}

void Hares::update(float dt, const View& view)
{
    if (m_model == nullptr) return;
    placeWaiting();

    constexpr float LIVELY = 250.0f; // Metres from the player. Further off they wait
    for (Resident& resident : m_hares)
    {
        Hare& hare = resident.hare;
        const glm::vec3 at = hare.position();
        resident.distance = glm::distance(at, view.camera);
        if (glm::distance(Heading::flat(at), Heading::flat(view.feet)) > LIVELY || !m_land.isLoaded(at.x, at.z)) continue;

        Hare::World world = worldFor(&hare);
        world.threat = view.feet;
        hare.update(world, dt);
        if (resident.distance < EYES_SEEN) updateEyes(resident, view, dt);
    }
    collectForDrawing();
}

void Hares::updateEyes(Resident& resident, const View& view, float dt)
{
    const Hare& hare = resident.hare;
    EyeMood mood = EyeMood::Calm;
    EyeBehaviour::lookAhead(resident.eyes);
    switch (hare.doing())
    {
    case Hare::Doing::Fleeing:  mood = EyeMood::Scared; break;
    case Hare::Doing::Watching: mood = EyeMood::Surprised; EyeBehaviour::lookAt(resident.eyes, view.face); break;
    case Hare::Doing::Sitting:  if (view.daylight < 0.15f) mood = EyeMood::Sleepy; break;
    default: break;
    }
    EyeBehaviour::setMood(resident.eyes, mood);
    const glm::vec3 between(0.0f, m_frame.eye.y, m_frame.eye.z);
    m_eyeBehaviour.update(resident.eyes, hare.onHead(between), hare.joints()[Hare::Head].rotation, view.daylight, dt);
}

// -------------------------------------------------------------------------
// Drawing
// -------------------------------------------------------------------------

void Hares::collectForDrawing()
{
    std::vector<const Resident*> seen;
    for (const Resident& resident : m_hares)
        if (resident.distance < SEEN) seen.push_back(&resident);
    std::ranges::sort(seen, {}, &Resident::distance);

    m_distances.clear();
    m_places.clear();
    m_eyeData.clear();
    for (const Resident* resident : seen) m_distances.push_back(resident->distance);

    // The vertices of every object are given from the origin of the whole model, but it turns about its joint
    for (const int part : m_parts)
        for (const Resident* resident : seen)
        {
            if (part < 0) { m_places.push_back(ModelInstance::make(glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 1.0f)); continue; }
            const Hare::Joint& joint = resident->hare.joints()[part];
            m_places.push_back(ModelInstance::make(joint.position - joint.rotation * m_frame.joints[part], joint.rotation, 1.0f));
        }
    m_herd->setPlaces(m_places);

    for (const Resident* resident : seen)
    {
        if (resident->distance > EYES_SEEN || m_eyeData.size() + 2 > MOST_EYES) break;
        const CEyes& eyes = resident->eyes;
        for (const float side : { -1.0f, 1.0f })
        {
            const glm::quat faces  = resident->hare.joints()[Hare::Head].rotation * glm::angleAxis(-side * EYE_OUTWARD, glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::vec3 centre = resident->hare.onHead({ side * m_frame.eye.x, m_frame.eye.y, m_frame.eye.z });
            m_eyeData.push_back(OrbData{
                .centreAndSpeciesIdx = { centre, static_cast<float>(m_species) },
                .forwardAndRadius    = { faces * glm::vec3(0.0f, 0.0f, -1.0f), side * EYE_RADIUS },
                .rightPadded         = { faces * glm::vec3(1.0f, 0.0f, 0.0f), eyes.lowerLid },
                .upPadded            = { faces * glm::vec3(0.0f, 1.0f, 0.0f), eyes.lidSlant },
                .gazeDirDilationAndEyelidClosure = { eyes.gazeDirection.x, eyes.gazeDirection.y, eyes.pupilDilation, eyes.eyelidClosure } });
        }
    }
    m_eyeInstances.update(m_eyeData.data(), m_eyeData.size());
}

void Hares::draw(float reach) const
{
    if (m_model == nullptr || m_distances.empty()) return;
    const auto within = [this](float distance) { return static_cast<int>(std::ranges::upper_bound(m_distances, distance) - m_distances.begin()); };
    const int near = within(std::min(SIMPLER, reach)), all = within(reach);
    m_herd->draw(0, 0, near);
    m_herd->draw(1, near, all - near);
}

void Hares::drawEyes() const
{
    if (m_eyeInstances.count() == 0) return;
    Uniforms::useProgram(m_eyeProgram);
    glUniform3f(Uniforms::AnimalEye::LidColour, LIDS.r, LIDS.g, LIDS.b);
    Assets::Instance().getSpeciesUBO().bind();
    glBindVertexArray(m_eyeVAO);
    glDrawElementsInstanced(GL_TRIANGLES, m_eyeIndexCount, GL_UNSIGNED_INT, nullptr, m_eyeInstances.count());
    glBindVertexArray(0);
}
