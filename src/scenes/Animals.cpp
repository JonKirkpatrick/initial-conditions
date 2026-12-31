#include "scenes/Animals.h"
#include "core/Assets.h"
#include "environment/CollisionWorld.h"
#include "environment/Heading.h"
#include "environment/Land.h"
#include "renderer/ShaderLocations.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <glm/gtc/constants.hpp>
#include <iostream>
#include <nlohmann/json.hpp>
#include <span>

namespace {

constexpr float EYES_SEEN = 150.0f; // Metres
constexpr float SIMPLER   = 35.0f;  // Metres beyond which the simpler version will do, for one as big as a hare
constexpr int   MOST_SPECIES = 128; // As in animalEye.frag

} // namespace

Animals::Animals(const Land& land, const CollisionWorld& collision, const std::string& path)
    : m_land(land), m_collision(collision), m_eyeProgram(Assets::Instance().getGLProgram("AnimalEye"))
{
    load(path);
    buildEyeball();
}

Animals::~Animals()
{
    glDeleteVertexArrays(1, &m_eyeVAO);
    glDeleteBuffers(1, &m_eyeVBO);
    glDeleteBuffers(1, &m_eyeEBO);
}

void Animals::load(const std::string& path)
{
    std::ifstream file(path);
    if (!file)
    {
        std::cerr << "Could not open " << path << std::endl;
        return;
    }
    const nlohmann::json entries = nlohmann::json::parse(file, nullptr, false);
    if (!entries.is_array()) std::cerr << path << " is not a list of animals" << std::endl;
    else for (const nlohmann::json& entry : entries) learn(entry);
}

bool Animals::learn(const nlohmann::json& entry)
try
{
    Kind kind;
    kind.name    = entry.at("name");
    kind.model   = Assets::Instance().getModel(entry.at("model").get<std::string>());
    kind.species = Assets::Instance().getSpeciesId(kind.name);
    if (kind.model == nullptr || kind.species < 0 || kind.species >= MOST_SPECIES)
    {
        std::cerr << "There is no model or species for " << kind.name << std::endl;
        return false;
    }
    const std::string moves = entry.value("moves", "walks");
    kind.moves = moves == "hops" ? Kind::Moves::Hops : moves == "flies" ? Kind::Moves::Flies : Kind::Moves::Walks;
    kind.group = std::max(entry.value("group", kind.group), 1);
    kind.from  = entry.value("from", kind.from);
    kind.to    = std::max(entry.value("to", kind.to), kind.from + 1.0f);

    const nlohmann::json& eye = entry.at("eye");
    kind.eyeRadius  = eye.value("radius", kind.eyeRadius);
    kind.eyeOutward = eye.value("outward", kind.eyeOutward);
    for (int i = 0; i < 3; ++i) kind.lids[i] = eye.at("lids").at(i);

    const nlohmann::json habits = entry.value("habits", nlohmann::json::object());
    Animal::Habits& h = kind.habits;
    for (const auto& [name, value] : { std::pair("notices", &h.notices), std::pair("scares", &h.scares), std::pair("safe", &h.safe),
                                       std::pair("roams", &h.roams), std::pair("nearest", &h.nearest),
                                       std::pair("furthest", &h.furthest), std::pair("grazes", &h.grazes), std::pair("highest", &h.highest) })
        *value = habits.value(name, *value);

    const nlohmann::json legs = entry.value("legs", nlohmann::json::object());
    Quadruped::Settings& s = kind.legs;
    for (const auto& [name, value] : { std::pair("walkSpeed", &s.walkSpeed), std::pair("walkTime", &s.walkTime),
                                       std::pair("runSpeed", &s.runSpeed), std::pair("runTime", &s.runTime),
                                       std::pair("turnSpeed", &s.turnSpeed), std::pair("gains", &s.gains),
                                       std::pair("bounds", &s.bounds), std::pair("neckDown", &s.neckDown),
                                       std::pair("headDown", &s.headDown), std::pair("neckUp", &s.neckUp),
                                       std::pair("radius", &s.radius), std::pair("height", &s.height) })
        *value = legs.value(name, *value);
    s.flatFeet = legs.value("flatFeet", s.flatFeet);

    const nlohmann::json flight = entry.value("flight", nlohmann::json::object());
    Bird::Settings& b = kind.bird;
    for (const auto& [name, value] : { std::pair("walkSpeed", &b.walkSpeed), std::pair("walkTime", &b.walkTime), std::pair("turnSpeed", &b.turnSpeed),
                                       std::pair("upright", &b.upright), std::pair("neckUp", &b.neckUp), std::pair("bows", &b.bows),
                                       std::pair("headDown", &b.headDown), std::pair("bobs", &b.bobs), std::pair("waddles", &b.waddles),
                                       std::pair("radius", &b.radius), std::pair("height", &b.height) })
        *value = legs.value(name, *value);
    for (const auto& [name, value] : { std::pair("speed", &b.flySpeed), std::pair("climbs", &b.climbs), std::pair("cruises", &b.cruises),
                                       std::pair("flapTime", &b.flapTime), std::pair("flaps", &b.flaps), std::pair("glides", &b.glides),
                                       std::pair("stays", &b.stays), std::pair("soars", &b.soars), std::pair("circles", &b.circles),
                                       std::pair("folded", &b.folded), std::pair("drops", &b.drops) })
        *value = flight.value(name, *value);
    b.tucks = flight.value("tucks", b.tucks);

    std::span<const char* const> names;
    if (kind.moves == Kind::Moves::Flies)
    {
        kind.birdFrame = Bird::Frame::of(*kind.model);
        kind.eye       = kind.birdFrame.eye;
        kind.joints.assign(kind.birdFrame.joints.begin(), kind.birdFrame.joints.end());
        names = Bird::PART_NAMES;
    }
    else if (kind.moves == Kind::Moves::Hops)
    {
        kind.hare = Hare::Frame::of(*kind.model);
        kind.eye  = kind.hare.eye;
        kind.joints.assign(kind.hare.joints.begin(), kind.hare.joints.end());
        names = Hare::PART_NAMES;
    }
    else
    {
        kind.frame = Quadruped::Frame::of(*kind.model);
        kind.eye   = kind.frame.eye;
        kind.joints.assign(kind.frame.joints.begin(), kind.frame.joints.end());
        names = Quadruped::PART_NAMES;
    }
    for (const ModelNode& node : kind.model->nodes())
    {
        const auto part = std::ranges::find_if(names, [&](const char* name) { return node.name == name; });
        kind.parts.push_back(part != names.end() ? static_cast<int>(part - names.begin()) : -1);
    }
    kind.herd = std::make_unique<ModelHerd>(*kind.model);

    if (const auto known = std::ranges::find(m_kinds, kind.name, &Kind::name); known != m_kinds.end())
    {
        remove(kind.name);
        *known = std::move(kind);
    }
    else m_kinds.push_back(std::move(kind));
    return true;
}
catch (const nlohmann::json::exception& e)
{
    std::cerr << "An animal can't be read: " << e.what() << std::endl;
    return false;
}

float Animals::Kind::radius() const
{
    constexpr float HARE = 0.3f;
    return moves == Moves::Hops ? HARE : moves == Moves::Flies ? bird.radius : legs.radius;
}

float Animals::Kind::height() const { return moves == Moves::Hops ? 1.0f : moves == Moves::Flies ? bird.height : legs.height; }

int Animals::kindCalled(std::string_view name) const
{
    const auto kind = std::ranges::find(m_kinds, name, &Kind::name);
    if (kind != m_kinds.end()) return static_cast<int>(kind - m_kinds.begin());
    std::cerr << "There is no animal called " << name << std::endl;
    return -1;
}

void Animals::buildEyeball()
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

std::unique_ptr<Animal> Animals::make(const Kind& kind, glm::vec2 place, glm::vec2 heading, std::uint32_t seed) const
{
    const Animal::World world = worldFor(nullptr);
    switch (kind.moves)
    {
    case Kind::Moves::Hops:  return std::make_unique<Hare>(kind.hare, kind.habits, place, heading, seed, world);
    case Kind::Moves::Flies: return std::make_unique<Bird>(kind.birdFrame, kind.bird, kind.habits, place, heading, seed, world);
    case Kind::Moves::Walks: break;
    }
    return std::make_unique<Quadruped>(kind.frame, kind.legs, kind.habits, place, heading, seed, world);
}

void Animals::add(int index, glm::vec2 place, glm::vec2 heading)
{
    Resident resident;
    resident.kind = index;
    resident.animal = make(m_kinds[index], place, heading, m_rng());
    m_residents.push_back(std::move(resident));
}

void Animals::scatter(std::string_view name, int count, glm::vec2 centre)
{
    constexpr int TRIES = 60; // To find a good place
    const int kind = kindCalled(name);
    if (kind < 0) return;
    for (; count > 0; count -= m_kinds[kind].group) m_waiting.push_back({ kind, std::min(count, m_kinds[kind].group), centre, TRIES });
}

bool Animals::isRoomAt(glm::vec2 place, const Kind& kind) const
{
    constexpr float DRY = 1.0f, LEVEL = 0.9f; // Metres above the sea, height of the normal
    const float room = kind.radius() + 0.3f;
    if (!m_land.isLoaded(place.x, place.y)) return false;
    const float height = m_land.heightAt(place.x, place.y);
    if (height < m_land.stillWaterAt(place.x, place.y) + DRY || height > m_land.seaLevel() + kind.habits.highest || m_land.normalAt(place.x, place.y).y < LEVEL) return false;
    bool blocked = false;
    m_collision.forEachPropContact({ place.x, height + room, place.y }, room, [&](const glm::vec3&, float, float) { blocked = true; });
    return !blocked && std::ranges::none_of(m_residents, [&](const Resident& other)
    {
        return glm::distance(Heading::flat(other.animal->position()), place) < room + other.animal->radius();
    });
}

void Animals::placeWaiting()
{
    std::erase_if(m_waiting, [this](Waiting& waiting)
    {
        const Kind& kind = m_kinds[waiting.kind];
        if (!m_land.isLoaded(waiting.centre.x, waiting.centre.y)) return false;
        std::uniform_real_distribution<float> way(0.0f, glm::two_pi<float>()), away(kind.from, kind.to);
        while (waiting.tries-- > 0)
        {
            const float     angle  = way(m_rng);
            const glm::vec2 middle = waiting.centre + away(m_rng) * glm::vec2(std::cos(angle), std::sin(angle));
            if (!isRoomAt(middle, kind)) continue;

            // The others of its group go around the first one
            int placed = 0;
            for (int i = 0; i < 12 * waiting.count && placed < waiting.count; ++i)
            {
                const float     turn = way(m_rng), spread = (2.0f + 4.0f * kind.radius()) * std::sqrt(static_cast<float>(i));
                const glm::vec2 place = middle + spread * glm::vec2(std::cos(turn), std::sin(turn));
                if (!isRoomAt(place, kind)) continue;
                add(waiting.kind, place, { std::cos(turn * 3.0f), std::sin(turn * 3.0f) });
                ++placed;
            }
            return true;
        }
        std::cerr << "There is no room for a " << kind.name << " near " << waiting.centre.x << ", " << waiting.centre.y << std::endl;
        return true;
    });
}

void Animals::drop(std::string_view name, int count, glm::vec2 place, glm::vec2 ahead)
{
    const int kind = kindCalled(name);
    if (kind < 0) return;
    const float     spacing = 1.0f + 3.6f * m_kinds[kind].radius();
    const float     distance = std::max(m_kinds[kind].habits.scares + 2.0f, 8.0f);
    const int       wide = std::max(static_cast<int>(std::ceil(std::sqrt(static_cast<float>(count) * 1.5f))), 1);
    const glm::vec2 right(-ahead.y, ahead.x);
    for (int i = 0; i < count; ++i)
    {
        const float across = static_cast<float>(i % wide) - 0.5f * static_cast<float>(std::min(wide, count) - 1);
        add(kind, place + ahead * (distance + spacing * static_cast<float>(i / wide)) + right * (spacing * across), -ahead);
    }
}

Animals::Resident* Animals::settle(std::string_view name, glm::vec2 place, glm::vec2 heading)
{
    constexpr int   TRIES = 160;
    constexpr float WIDER = 0.55f, GOLDEN = 2.39996f; // Metres, radians: a spiral that covers the ground evenly
    const int kind = kindCalled(name);
    if (kind < 0) return nullptr;
    for (int i = 0; i < TRIES; ++i)
    {
        const float     away = WIDER * std::sqrt(static_cast<float>(i)), turn = GOLDEN * static_cast<float>(i);
        const glm::vec2 at   = place + away * glm::vec2(std::cos(turn), std::sin(turn));
        if (!isRoomAt(at, m_kinds[kind])) continue;
        add(kind, at, heading);
        return &m_residents.back();
    }
    return nullptr;
}

void Animals::remove(std::string_view name)
{
    m_big.clear();
    std::erase_if(m_residents, [&](const Resident& resident) { return m_kinds[resident.kind].name == name; });
}

// -------------------------------------------------------------------------
// Living there
// -------------------------------------------------------------------------

glm::vec2 Animals::aroundOthers(const Animal& animal, glm::vec2 from, glm::vec2 to) const
{
    /// Whether it would be in another's way there, more than it already is.
    const auto isInTheWay = [&](const Animal& other)
    {
        const float room = animal.radius() + other.radius();
        const glm::vec2 at = Heading::flat(other.position());
        return &other != &animal && glm::distance(to, at) < std::min(room, glm::distance(from, at)) - 1.0e-4f
            && std::abs(other.position().y - animal.position().y) < other.height();
    };
    for (const Animal* other : m_big)
    {
        if (!isInTheWay(*other)) continue;
        const glm::vec2 at = Heading::flat(other->position()), off = to - at; // Past it, and no closer than before
        to = at + off * (std::min(animal.radius() + other->radius(), glm::distance(from, at)) / std::max(glm::length(off), 1.0e-3f));
    }
    // Past one and into the next? Then it waits
    return std::ranges::any_of(m_big, [&](const Animal* other) { return isInTheWay(*other); }) ? from : to;
}

Animal::World Animals::worldFor(const Animal* animal) const
{
    Animal::World world;
    world.seaLevel = m_land.seaLevel();
    world.water    = [this](float x, float z) { return m_land.stillWaterAt(x, z); };
    if (animal == nullptr)
    {
        world.height = [this](float x, float z) { return m_land.groundAt(x, z); };
        return world;
    }
    // Bridges and boulders carry it, as they do everyone
    world.height = [this, animal](float x, float z) { return m_land.floorAt(x, animal->position().y, z); };
    world.slide  = [this, animal](glm::vec2 from, glm::vec2 to, float dt)
    {
        to = aroundOthers(*animal, from, to);
        const float feet = animal->position().y;
        const CollisionWorld::Body body{ .radius = animal->radius(), .feet = feet + 0.1f, .head = feet + animal->height() };
        glm::vec3 velocity(0.0f);
        const sf::Vector2f end = m_collision.slide({ from.x, from.y }, { to.x, to.y }, dt, body, velocity);
        return glm::vec2(end.x, end.y);
    };
    world.isClear = [this, animal](const glm::vec3& point)
    {
        bool clear = true;
        m_collision.forEachPropContact(point, animal->radius(), [&](const glm::vec3&, float, float) { clear = false; });
        return clear && std::ranges::none_of(m_residents, [&](const Resident& other)
        {
            // Birds that are about to land somewhere have taken that place
            const Bird*     bird = dynamic_cast<const Bird*>(other.animal.get());
            const glm::vec2 at   = bird != nullptr ? bird->spot() : Heading::flat(other.animal->position());
            return other.animal.get() != animal && glm::distance(at, Heading::flat(point)) < animal->radius() + other.animal->radius() + 0.3f
                && point.y < m_land.heightAt(at.x, at.y) + other.animal->height();
        });
    };
    return world;
}

void Animals::update(float dt, const View& view)
{
    placeWaiting();

    constexpr float LIVELY = 250.0f, BIG = 0.38f; // Metres from the player, further off they wait; and metres of radius
    m_big.clear();
    for (const Resident& resident : m_residents)
        if (resident.animal->radius() > BIG) m_big.push_back(resident.animal.get());

    for (Resident& resident : m_residents)
    {
        Animal& animal = *resident.animal;
        const glm::vec3 at = animal.position();
        resident.distance = glm::distance(at, view.camera);
        const Bird* bird = m_kinds[resident.kind].moves == Kind::Moves::Flies ? static_cast<const Bird*>(&animal) : nullptr;
        const float lively = bird != nullptr && bird->flight() != Bird::Flight::Grounded ? 1.5f * SEEN : LIVELY; // None hangs still in the sky
        if (glm::distance(Heading::flat(at), Heading::flat(view.feet)) > lively || !m_land.isLoaded(at.x, at.z)) continue;

        Animal::World world = worldFor(&animal);
        world.threat = view.feet;
        animal.update(world, dt);
        if (resident.distance < EYES_SEEN) updateEyes(resident, view, dt);
    }
    collectForDrawing();
}

void Animals::updateEyes(Resident& resident, const View& view, float dt)
{
    const Animal& animal = *resident.animal;
    EyeMood mood = EyeMood::Calm;
    EyeBehaviour::lookAhead(resident.eyes);
    switch (animal.doing())
    {
    case Animal::Doing::Fleeing:  mood = EyeMood::Scared; break;
    case Animal::Doing::Watching: mood = EyeMood::Surprised; EyeBehaviour::lookAt(resident.eyes, view.face); break;
    case Animal::Doing::Resting:  if (view.daylight < 0.15f) mood = EyeMood::Sleepy; break;
    default: break;
    }
    EyeBehaviour::setMood(resident.eyes, mood);
    const glm::vec3& eye = m_kinds[resident.kind].eye;
    m_eyeBehaviour.update(resident.eyes, animal.onHead({ 0.0f, eye.y, eye.z }), animal.head().rotation, view.daylight, dt);
}

// -------------------------------------------------------------------------
// Drawing
// -------------------------------------------------------------------------

void Animals::collectForDrawing()
{
    m_eyeData.clear();
    std::vector<const Resident*> seen;
    for (std::size_t index = 0; index < m_kinds.size(); ++index)
    {
        Kind& kind = m_kinds[index];
        seen.clear();
        for (const Resident& resident : m_residents)
            if (resident.kind == static_cast<int>(index) && resident.distance < SEEN) seen.push_back(&resident);
        std::ranges::sort(seen, {}, &Resident::distance);

        kind.distances.clear();
        for (const Resident* resident : seen) kind.distances.push_back(resident->distance);
        if (seen.empty()) continue;

        // The vertices of every object are given from the origin of the whole model, but it turns about its joint
        m_places.clear();
        for (const int part : kind.parts)
            for (const Resident* resident : seen)
            {
                if (part < 0) { m_places.push_back(ModelInstance::make(glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 1.0f)); continue; }
                const Animal::Joint& joint = resident->animal->joints()[part];
                m_places.push_back(ModelInstance::make(joint.position - joint.rotation * kind.joints[part] * joint.scale, joint.rotation, joint.scale));
            }
        kind.herd->setPlaces(m_places);

        for (const Resident* resident : seen)
        {
            if (resident->distance > EYES_SEEN || m_eyeData.size() + 2 > MOST_EYES) break;
            const CEyes& eyes = resident->eyes;
            for (const float side : { -1.0f, 1.0f })
            {
                const glm::quat faces  = resident->animal->head().rotation * glm::angleAxis(-side * kind.eyeOutward, glm::vec3(0.0f, 1.0f, 0.0f));
                const glm::vec3 centre = resident->animal->onHead({ side * kind.eye.x, kind.eye.y, kind.eye.z });
                m_eyeData.push_back(OrbData{
                    .centreAndSpeciesIdx = { centre, static_cast<float>(kind.species) },
                    .forwardAndRadius    = { faces * glm::vec3(0.0f, 0.0f, -1.0f), side * kind.eyeRadius },
                    .rightPadded         = { faces * glm::vec3(1.0f, 0.0f, 0.0f), eyes.lowerLid },
                    .upPadded            = { faces * glm::vec3(0.0f, 1.0f, 0.0f), eyes.lidSlant },
                    .gazeDirDilationAndEyelidClosure = { eyes.gazeDirection.x, eyes.gazeDirection.y, eyes.pupilDilation, eyes.eyelidClosure } });
            }
        }
    }
    m_eyeInstances.update(m_eyeData.data(), m_eyeData.size());
}

void Animals::draw(float reach) const
{
    for (const Kind& kind : m_kinds)
    {
        const auto within = [&](float distance) { return static_cast<int>(std::ranges::upper_bound(kind.distances, distance) - kind.distances.begin()); };
        const float size = kind.height();
        const int   near = within(std::min(SIMPLER * size, reach)), all = within(reach);
        kind.herd->draw(0, 0, near);
        kind.herd->draw(1, near, all - near);
    }
}

void Animals::drawEyes() const
{
    if (m_eyeInstances.count() == 0) return;
    std::array<glm::vec3, MOST_SPECIES> lids{};
    for (const Kind& kind : m_kinds) lids[kind.species] = kind.lids;
    Uniforms::useProgram(m_eyeProgram);
    glUniform3fv(Uniforms::AnimalEye::LidColours, MOST_SPECIES, &lids[0].x);
    Assets::Instance().getSpeciesUBO().bind();
    glBindVertexArray(m_eyeVAO);
    glDrawElementsInstanced(GL_TRIANGLES, m_eyeIndexCount, GL_UNSIGNED_INT, nullptr, m_eyeInstances.count());
    glBindVertexArray(0);
}
