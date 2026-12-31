#include "scenes/Figures.h"
#include "core/Assets.h"
#include "core/ToGlm.h"
#include "ecs/EntityManager.hpp"
#include "environment/Land.h"
#include "scenes/Orbs.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>

namespace {

constexpr float SIMPLER = 32.0f, SEEN = 1000.0f; // Metres beyond which the simpler version will do, and none at all

} // namespace

Figures::Figures(EntityManager& entities, const Land& land, Orbs& orbs, const std::string& path)
    : m_entityManager(entities), m_land(land), m_orbs(orbs)
{
    load(path);
}

Figures::~Figures() = default;

void Figures::load(const std::string& path)
try
{
    std::ifstream file(path);
    if (!file)
    {
        std::cerr << "Could not open " << path << std::endl;
        return;
    }
    const Assets& assets = Assets::Instance();
    for (const nlohmann::json& entry : nlohmann::json::parse(file))
    {
        Kind kind;
        kind.name  = entry.at("name");
        kind.model = assets.getModel(entry.at("model").get<std::string>());
        for (int i = 0; i < assets.getOrbFancyUBO().count(); ++i)
            if (assets.getOrbFancyName(i) == kind.name) kind.character = i;
        if (kind.model == nullptr || kind.character < 0)
        {
            std::cerr << path << ": there is no model or character for " << kind.name << std::endl;
            continue;
        }

        const nlohmann::json& eye = entry.at("eye");
        kind.eyes.species = assets.getSpeciesId("Fancy" + kind.name);
        kind.eyes.radius  = eye.value("radius", kind.eyes.radius);
        kind.eyes.outward = eye.value("outward", kind.eyes.outward);
        for (int i = 0; i < 3; ++i) kind.eyes.lids[i] = eye.at("lids").at(i);

        const nlohmann::json moves = entry.value("moves", nlohmann::json::object()), body = entry.value("body", nlohmann::json::object());
        CharacterControl::Settings& m = kind.moves;
        m.walks   = true;
        m.springs = moves.contains("springKick");
        m.glides  = moves.contains("glideSpeed");
        for (const auto& [name, value] : { std::pair("speed", &m.hopSpeed), std::pair("grip", &m.walkGrip), std::pair("slowing", &m.slowing),
                                           std::pair("jump", &m.jumpKick), std::pair("airGrip", &m.airGrip), std::pair("swim", &m.swimSpeed), std::pair("runFaster", &m.runFaster), std::pair("crouched", &m.crouched),
                                           std::pair("dive", &m.diveSpeed),
                                           std::pair("rollStart", &m.rollStart), std::pair("rollSpeed", &m.rollSpeed), std::pair("rollPush", &m.rollPush),
                                           std::pair("rollSteer", &m.rollSteer), std::pair("rollDownhill", &m.rollDownhill),
                                           std::pair("flipKick", &m.flipKick), std::pair("springKick", &m.springKick), std::pair("springMost", &m.springMost),
                                           std::pair("springGain", &m.springGain), std::pair("springTime", &m.springTime),
                                           std::pair("leapKick", &m.leapKick), std::pair("glideFall", &m.glideFall), std::pair("glideSpeed", &m.glideSpeed),
                                           std::pair("glideGrip", &m.glideGrip) })
            *value = moves.value(name, *value);
        Figure::Settings& b = kind.body;
        for (const auto& [name, value] : { std::pair("stride", &b.stride), std::pair("strideGain", &b.strideGain), std::pair("runs", &b.runs),
                                           std::pair("lean", &b.lean), std::pair("rollRadius", &b.rollRadius), std::pair("seated", &b.seated),
                                           std::pair("capHeight", &b.capHeight), std::pair("capPressed", &b.capPressed) })
            *value = body.value(name, *value);

        kind.frame = Figure::Frame::of(*kind.model);
        for (const ModelNode& node : kind.model->nodes())
        {
            const auto part = std::ranges::find_if(Figure::PART_NAMES, [&](const char* name) { return node.name == name; });
            kind.parts.push_back(part != Figure::PART_NAMES.end() ? static_cast<int>(part - Figure::PART_NAMES.begin()) : -1);
        }
        kind.herd   = std::make_unique<ModelHerd>(*kind.model);
        kind.inside = std::make_unique<ModelHerd>(*kind.model);
        m_kinds.push_back(std::move(kind));
    }
}
catch (const nlohmann::json::exception& e)
{
    std::cerr << path << " can't be read: " << e.what() << std::endl;
}

const Figures::Kind* Figures::kindOf(int character) const
{
    const auto kind = std::ranges::find(m_kinds, character, &Kind::character);
    return kind != m_kinds.end() ? &*kind : nullptr;
}

CharacterControl::Settings Figures::movesOf(int character) const
{
    const Kind* kind = kindOf(character);
    return kind != nullptr ? kind->moves : CharacterControl::Settings{};
}

void Figures::dress(SoAEntityHandle character) const
{
    COrb& orb = m_entityManager.getOrb(character);
    orb.isFigure = kindOf(orb.speciesIdx) != nullptr;
}

const Figure* Figures::of(SoAEntityHandle character) const
{
    const auto body = std::ranges::find_if(m_bodies, [&](const Body& other) { return other.entity == character; });
    return body != m_bodies.end() ? &body->figure : nullptr;
}

std::optional<Figure::Joint> Figures::face(SoAEntityHandle character) const
{
    const auto body = std::ranges::find_if(m_bodies, [&](const Body& other) { return other.entity == character; });
    if (body == m_bodies.end()) return std::nullopt;
    const glm::vec3& eye = m_kinds[body->kind].frame.eye;
    return Figure::Joint{ body->figure.onBody({ 0.0f, eye.y, eye.z }), body->figure.joints()[Figure::Body].rotation };
}

void Figures::update(float dt, const std::vector<Member>& members, const glm::vec3& camera, const std::optional<SoAEntityHandle>& inside)
{
    std::erase_if(m_bodies, [&](const Body& body)
    {
        return std::ranges::none_of(members, [&](const Member& member) { return member.entity == body.entity; });
    });

    for (const Member& member : members)
    {
        const COrb& orb = m_entityManager.getOrb(member.entity);
        if (!orb.isFigure) continue;
        const CTransform3D& t = m_entityManager.getTransform(member.entity);
        const CharacterControl& control = *member.control;

        Figure::Ball ball{ .centre = toGLMVec3(t.pos), .radius = orb.radius, .attitude = t.orientation(), .heading = control.heading(),
                           .onGround = !member.seat && control.isOnGround(), .rolls = control.isRolling(), .swims = control.isSwimming(),
                           .dives = control.isDiving(), .crouches = control.isCrouching(),
                           .onCap = control.isOnCap(), .glides = control.isGliding(), .pressed = control.isPressed(), .seat = member.seat };
        if (orb.body >= 0) ball.velocity = m_orbs.physics().bodies()[orb.body].velocity;

        auto body = std::ranges::find_if(m_bodies, [&](const Body& other) { return other.entity == member.entity; });
        if (body == m_bodies.end())
        {
            const Kind* kind = kindOf(orb.speciesIdx);
            m_bodies.push_back({ member.entity, static_cast<int>(kind - m_kinds.data()), Figure(kind->frame, kind->body, ball) });
            body = m_bodies.end() - 1;
        }
        body->figure.update(ball, [&](float x, float z) { return m_land.floorAt(x, ball.centre.y, z); }, dt);
        body->distance = glm::distance(ball.centre, camera);
    }
    collect(inside);
}

void Figures::collect(const std::optional<SoAEntityHandle>& inside)
{
    m_insideKind = -1;
    m_eyes.clear();
    std::vector<ModelInstance> places;
    std::vector<const Body*>   seen;
    for (std::size_t index = 0; index < m_kinds.size(); ++index)
    {
        Kind& kind = m_kinds[index];
        seen.clear();
        for (const Body& body : m_bodies)
            if (body.kind == static_cast<int>(index) && body.distance < SEEN) seen.push_back(&body);
        std::ranges::sort(seen, {}, &Body::distance);
        kind.distances.clear();
        for (const Body* body : seen) kind.distances.push_back(body->distance);
        if (seen.empty()) continue;

        // The vertices of every object are given from the origin of the whole model, but it turns about its joint
        const auto placed = [&](const Body& body, int part)
        {
            if (part < 0) return ModelInstance::make(glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 0.0f);
            const Figure::Joint& joint = body.figure.joints()[part];
            const glm::vec3 origin = kind.frame.joints[part] * glm::vec3(joint.stretch, 1.0f, 1.0f) * joint.scale;
            return ModelInstance::make(joint.position - joint.rotation * origin, joint.rotation, joint.scale, joint.stretch);
        };
        const auto place = [&](ModelHerd& herd, bool isInside)
        {
            places.clear();
            for (const int part : kind.parts)
                for (const Body* body : seen)
                {
                    // Nobody sees their own head
                    const bool hidden = isInside && body->entity == *inside
                        && (part == Figure::Body || part == Figure::Hair || part == Figure::HairFlat || (part >= Figure::Cap && part <= Figure::FeelerL) || part == Figure::ArmR || part == Figure::ArmL);
                    places.push_back(placed(*body, hidden ? -1 : part));
                }
            herd.setPlaces(places);
        };
        place(*kind.herd, false);
        if (inside && std::ranges::any_of(seen, [&](const Body* body) { return body->entity == *inside; }))
        {
            place(*kind.inside, true);
            m_insideKind = static_cast<int>(index);
        }

        for (const Body* body : seen)
        {
            if (inside && body->entity == *inside) continue;
            const Figure::Joint& head = body->figure.joints()[Figure::Body];
            m_eyes.add(kind.eyes, body->figure.onBody({ 0.0f, kind.frame.eye.y, kind.frame.eye.z }), kind.frame.eye.x, head.rotation, m_entityManager.getEyes(body->entity));
        }
    }
    m_eyes.upload();
}

void Figures::drawHerd(const ModelHerd& herd, const std::vector<float>& distances, float reach)
{
    const auto within = [&](float distance) { return static_cast<int>(std::ranges::upper_bound(distances, distance) - distances.begin()); };
    const int  near = within(std::min(SIMPLER, reach)), all = within(reach);
    herd.draw(0, 0, near);
    herd.draw(1, near, all - near);
}

void Figures::draw() const
{
    for (std::size_t i = 0; i < m_kinds.size(); ++i)
        drawHerd(static_cast<int>(i) == m_insideKind ? *m_kinds[i].inside : *m_kinds[i].herd, m_kinds[i].distances, SEEN);
}

void Figures::drawShadows(float reach) const
{
    for (const Kind& kind : m_kinds) drawHerd(*kind.herd, kind.distances, reach);
}

void Figures::drawEyes() const { m_eyes.draw(); }
