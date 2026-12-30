#include "scenes/OnFoot.h"
#include "audio/AudioManager.h"
#include "audio/SeaSounds.h"
#include "core/Assets.h"
#include "core/ToGlm.h"
#include "ecs/EntityManager.hpp"
#include "environment/CollisionWorld.h"
#include "environment/Land.h"
#include "renderer/Splashes.h"

#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>

namespace {
constexpr float FLOATING_DEPTH = 1.30f; // Metres of the player under water when they float
constexpr float EYES_ABOVE_SEA = 0.30f; // Metres, unless they dive
constexpr float STRETCHED_OUT  = 1.20f; // Metres by which the eyes of a diver are closer to the lowest part of them

float length(const sf::Vector3f& v)
{
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

float dot(const sf::Vector3f& a, const sf::Vector3f& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
}

OnFoot::OnFoot(EntityManager& entities, const Land& land, const CollisionWorld& collision, Splashes& splashes, SeaSounds& seaSounds,
               const SoAEntityHandle& player, const SoAEntityHandle& camera, const PlayerConfig& config)
    : m_entityManager(entities), m_land(land), m_collision(collision), m_splashes(splashes), m_seaSounds(seaSounds)
    , m_player(player), m_camera(camera), m_playerConfig(config)
{
}

void OnFoot::handlePlayerMovement(sf::Vector2f looked, float dt)
{
    const SoAEntityHandle e = m_player;
    if (!m_entityManager.hasTransform(e) || !m_entityManager.hasInput(e) ||
        !m_entityManager.hasPhysics(e))
        return;

    auto& t     = m_entityManager.getTransform(e);
    auto& input = m_entityManager.getInput(e);
    auto& phys  = m_entityManager.getPhysics(e);
    // === Locomotion State ===
    phys.isCrouching = input.crouch;
    phys.isSprinting = (input.sprint || input.hurry) && !phys.isCrouching;

    float moveSpeed = m_playerConfig.MOVE_SPEED;
    if (phys.isSprinting) moveSpeed *= 3.0f;
    else if (phys.isCrouching) moveSpeed *= 0.6f;

    float yawDelta   = -looked.x * 0.002f;
    float pitchDelta = -looked.y * 0.002f;
    
    if (input.strafe)
    {
        if (input.left)  yawDelta -= m_playerConfig.ROTATION_SPEED * dt;
        if (input.right) yawDelta += m_playerConfig.ROTATION_SPEED * dt;
    }
    input.mouseDelta = {0.f, 0.f};

    if (yawDelta != 0.0f)
    {
        glm::quat globalYaw = glm::angleAxis(yawDelta, glm::vec3(0.0f, 1.0f, 0.0f));
        t.setOrientation(globalYaw * t.orientation());
    }

    if (pitchDelta != 0.0f)
    {
        glm::vec3 curForward = t.orientation() * glm::vec3(0.0f, 0.0f, -1.0f);
        glm::vec3 worldUp(0.0f, 1.0f, 0.0f);
        glm::vec3 localRight = glm::normalize(glm::cross(worldUp, curForward) * -1.0f); 
        glm::quat localPitch = glm::angleAxis(pitchDelta, localRight);
        glm::quat newOrientation = localPitch * t.orientation();
        glm::vec3 testForward = newOrientation * glm::vec3(0.0f, 0.0f, -1.0f);
        if (std::abs(testForward.y) < 0.99f) 
        {
            t.setOrientation(newOrientation);
        }
    }
    
    t.setOrientation(glm::normalize(t.orientation()));
    glm::quat q = t.orientation();
    glm::vec3 f = q * glm::vec3(0.0f, 0.0f, -1.0f);
    
    sf::Vector3f flatForward(f.x, 0.0f, f.z); 
    if (std::sqrt(flatForward.x*flatForward.x + flatForward.z*flatForward.z) > 0.001f)
        flatForward = Camera::normalize(flatForward);

    // === Water ===
    // Stretching out or standing up leaves the eyes where they are
    constexpr float STRETCHES = 2.5f; // Times per second
    const float stretched = m_diveFactor;
    m_diveFactor = std::clamp(m_diveFactor + (m_isDiving ? STRETCHES : -STRETCHES) * dt, 0.0f, 1.0f);
    t.pos.y     += STRETCHED_OUT * (m_diveFactor - stretched);
    checkPlayerDepth();
    if (phys.isSwimming)
    {
        swim(flatForward, dt);
        return;
    }
    // Wading gets harder the deeper it is
    moveSpeed *= glm::mix(1.0f, 0.35f, glm::smoothstep(0.15f, FLOATING_DEPTH, phys.waterDepth));

    // === Terrain Info ===
    const glm::vec3 below = m_land.floorNormalAt(t.pos.x, t.pos.y, t.pos.z);
    sf::Vector3f normal(below.x, below.y, below.z);

    sf::Vector3f terrainForward = flatForward - normal * dot(flatForward, normal);
    if (length(terrainForward) > 0.001f)
        terrainForward = Camera::normalize(terrainForward);
    else
        terrainForward = flatForward;

    sf::Vector3f right = {-terrainForward.z, 0.0f, terrainForward.x};

    // === Slope-based speed modifier ===
    float slopeFactor = 1.0f;
    float slopeCos = dot(terrainForward, normal);
    float slopeAngle = std::acos(std::clamp(slopeCos, -1.0f, 1.0f));

    if (slopeAngle > 0.06f)   // small deadzone
    {
        float grade = std::tan(slopeAngle);

        if (slopeCos < 0.0f) // === DOWNHILL ===
        {
            slopeFactor = 1.0f + std::clamp(grade * 0.65f, 0.0f, 0.22f);
        }
        else // === UPHILL ===
        {
            slopeFactor = 1.0f - std::clamp(grade * 1.1f, 0.0f, 0.18f);
        }
    }

    moveSpeed *= slopeFactor;

    // === Movement Direction ===
    const sf::Vector2f course  = input.course(!input.strafe);
    const sf::Vector3f moveDir = terrainForward * course.y + right * course.x;
    moveSpeed *= std::min(course.length(), 1.0f); // A stick can be pushed gently

    // === Apply Movement ===
    if (length(moveDir) > 0.001f)
    {
        sf::Vector3f desired = Camera::normalize(moveDir) * moveSpeed;

        if (phys.onGround)
        {
            sf::Vector3f desiredOnPlane = desired - normal * dot(desired, normal);
            if (length(desiredOnPlane) > 0.001f)
                desiredOnPlane = Camera::normalize(desiredOnPlane) * moveSpeed;

            t.velocity.x = desiredOnPlane.x;
            t.velocity.z = desiredOnPlane.z;
        }
        else
        {
            const float airControl = 0.25f;
            t.velocity.x = std::lerp(t.velocity.x, desired.x, airControl);
            t.velocity.z = std::lerp(t.velocity.z, desired.z, airControl);
        }
    }
    else if (phys.onGround)
    {
        t.velocity.x = 0.0f;
        t.velocity.z = 0.0f;
        t.velocity.y = 0.0f;
    }

    // === Jumping ===
    if (input.jump && phys.onGround && !phys.isCrouching)
    {
        t.velocity.y = phys.jumpSpeed;
        phys.onGround = false;
    }

    // === Ground handling ===
    const float terrainHeight = m_land.floorAt(t.pos.x, t.pos.y, t.pos.z);

    if (phys.onGround)
    {
        float heightDiff = t.pos.y - terrainHeight;

        if (heightDiff < -0.2f)
        {
            t.pos.y = terrainHeight;
            t.velocity.y = 0.0f;
        }
        else if (heightDiff > 0.6f)
        {
            phys.onGround = false;
        }
        else
        {
            t.pos.y = std::lerp(t.pos.y, terrainHeight, 0.35f);
            t.velocity.y = std::min(t.velocity.y, 0.0f);
        }
    }
    else
    {
        if (t.velocity.y <= 0.0f && t.pos.y <= terrainHeight + 0.12f)
        {
            t.pos.y = terrainHeight;
            t.velocity.y = 0.0f;
            phys.onGround = true;
        }
    }
}

void OnFoot::checkPlayerDepth()
{
    auto& t    = m_entityManager.getTransform(m_player);
    auto& phys = m_entityManager.getPhysics(m_player);

    const float ground = m_land.heightAt(t.pos.x, t.pos.z);
    if (ground > m_land.highestWaterAt(t.pos.x, t.pos.z))
    {
        phys.waterDepth = 0.0f;
        phys.isSwimming = false;
        m_isDiving      = false;
        return;
    }

    // For a diver, as if they stood upright with their eyes at the same height
    const OrbPhysics::Water::Surface sea = m_land.seaAt(t.pos.x, t.pos.z);
    const bool wasDry = phys.waterDepth <= 0.0f;
    phys.waterDepth   = std::max(sea.height - (t.pos.y - STRETCHED_OUT * m_diveFactor), 0.0f);

    // Waves come and go, so it takes a bit more to lift someone who stands than to keep them afloat
    const float needed = FLOATING_DEPTH + (phys.isSwimming ? -0.1f : 0.1f);
    phys.isSwimming    = sea.height - ground > needed && phys.waterDepth > 0.0f;
    m_isDiving         = m_isDiving && phys.isSwimming;

    constexpr float SPLASH_SPEED = 2.0f;
    const float     falling      = sea.velocity.y - t.velocity.y;
    if (wasDry && phys.waterDepth > 0.0f && falling > SPLASH_SPEED)
    {
        const glm::dvec3 place(t.pos.x, sea.height, t.pos.z);
        m_splashes.splash(place, 0.6f, falling);
        m_seaSounds.splash(place, 0.6f, falling);
    }
}

void OnFoot::swim(const sf::Vector3f& forward, float dt)
{
    auto& t     = m_entityManager.getTransform(m_player);
    auto& input = m_entityManager.getInput(m_player);
    auto& phys  = m_entityManager.getPhysics(m_player);
    phys.onGround    = false;
    phys.isCrouching = false;

    const glm::vec2 ahead(forward.x, forward.z), right(-forward.z, forward.x);
    const sf::Vector2f stroke = input.course(!input.strafe);
    glm::vec2 way = ahead * stroke.y + right * stroke.x;
    if (glm::length(way) > 1.0f) way = glm::normalize(way);

    constexpr float SHARE = 0.4f, FASTER = 2.0f; // Of the walking speed
    const OrbPhysics::Water::Surface sea = m_land.seaAt(t.pos.x, t.pos.z);
    const float speed = m_playerConfig.MOVE_SPEED * SHARE * (phys.isSprinting ? FASTER : 1.0f);

    // Below the surface they go where they look, and slowly rise when they do nothing
    const float eyesBelow = sea.height - (t.pos.y + eyeHeight());
    if (input.crouch && !m_isDiving)
    {
        m_isDiving = true;
        m_splashes.stir({ t.pos.x, sea.height, t.pos.z }, 0.5f, 1.5f);
    }
    else if (!input.crouch && eyesBelow <= -EYES_ABOVE_SEA)
    {
        m_isDiving = false;
    }
    if (m_isDiving)
    {
        const glm::vec3 looking = t.orientation() * glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec2 aside   = right * stroke.x;
        glm::vec3 course = looking * stroke.y + glm::vec3(aside.x, 0.0f, aside.y);
        course.y += static_cast<float>(input.jump) - static_cast<float>(input.crouch);

        constexpr float RISES = 0.4f; // Metres per second
        glm::vec3 wanted = sea.velocity * std::exp(-0.6f * std::max(eyesBelow, 0.0f)); // Waves do not reach deep
        if (glm::length(course) > 0.001f) wanted += course / std::max(glm::length(course), 1.0f) * speed;
        else                              wanted.y += RISES;

        t.velocity.y += phys.gravity * dt; // The water carries them. sMovement adds gravity
        const float yields = 1.0f - std::exp(-2.5f * dt);
        t.velocity.x += (wanted.x - t.velocity.x) * yields;
        t.velocity.y += (wanted.y - t.velocity.y) * yields;
        t.velocity.z += (wanted.z - t.velocity.z) * yields;
        return;
    }

    // 1. Along the water, which moves by itself
    glm::vec2 wanted(sea.velocity.x, sea.velocity.z);
    wanted += way * speed;
    const float follows = 1.0f - std::exp(-2.5f * dt);
    t.velocity.x += (wanted.x - t.velocity.x) * follows;
    t.velocity.z += (wanted.y - t.velocity.z) * follows;

    // 2. Up and down with the waves. sMovement adds gravity
    const float share = phys.waterDepth / FLOATING_DEPTH;
    t.velocity.y += phys.gravity * std::min(share, 1.4f) * dt;
    t.velocity.y += (sea.velocity.y - t.velocity.y) * (1.0f - std::exp(-3.0f * std::min(share, 1.0f) * dt));

    constexpr float KICK = 3.0f; // Metres per second
    if (input.jump && share > 0.9f) t.velocity.y = std::max(t.velocity.y, sea.velocity.y + KICK);
}

void OnFoot::moveBodies(bool movesPlayer, float dt)
{
    m_entityManager.forEachPhysics([this, movesPlayer, dt](SoAEntityHandle e, CPhysics& p) {
        if (!m_entityManager.hasTransform(e)) return;
        if (!movesPlayer && e == m_player) return; // Goes where the character goes
        auto& t = m_entityManager.getTransform(e);

        if (!p.onGround)
            t.velocity.y -= p.gravity * dt;

        const sf::Vector2f start(t.pos.x, t.pos.z);
        const glm::vec3    before = toGLMVec3(t.pos);
        t.pos += t.velocity * dt;

        // Bumps their head
        const float tall    = p.isCrouching ? p.crouchHeight : p.standingHeight;
        const float ceiling = m_land.ceilingAt(before);
        if (t.velocity.y > 0.0f && t.pos.y + tall > ceiling)
        {
            t.pos.y      = std::max(before.y, ceiling - tall);
            t.velocity.y = 0.0f;
        }

        const CollisionWorld::Body body{
            .radius = p.colliderRadius,
            .feet   = t.pos.y,
            .head   = t.pos.y + tall
        };
        glm::vec3 velocity = toGLMVec3(t.velocity);
        const sf::Vector2f end = m_collision.slide(start, { t.pos.x, t.pos.z }, dt, body, velocity);
        t.pos      = { end.x, t.pos.y, end.y };
        t.velocity = { velocity.x, velocity.y, velocity.z };

        // Swimming sees to that itself
        float friction = p.isSwimming ? 0.0f : p.onGround ? p.groundFriction : p.airFriction;
        t.velocity.x *= std::max(0.0f, 1.0f - friction * dt);
        t.velocity.z *= std::max(0.0f, 1.0f - friction * dt);

        float groundY = m_land.floorAt(t.pos.x, std::max(before.y, t.pos.y), t.pos.z);
        const float groundSkin = 0.1f;

        if (t.pos.y < groundY)
        {
            t.pos.y = groundY;
            if (t.velocity.y < 0.0f)
            {
                t.velocity.y = 0.0f;
                p.onGround = !p.isSwimming;
            }
        }
        else if (p.isSwimming)
        {
            p.onGround = false;
        }
        else if (t.pos.y <= groundY + groundSkin)
        {
            p.onGround = true;
        }
        else
        {
            p.onGround = false;
        }
    });
}

void OnFoot::sGaitAndFootsteps(float dt)
{
    m_entityManager.forEachGaitCycle([this, dt](SoAEntityHandle e, CGaitCycle& gait)
    {
        if (!m_entityManager.hasTransform(e) || !m_entityManager.hasPhysics(e))
            return;

        auto& t    = m_entityManager.getTransform(e);
        auto& phys = m_entityManager.getPhysics(e);

        float horizSpeed = std::sqrt(t.velocity.x*t.velocity.x + t.velocity.z*t.velocity.z);
        float previousPhase = gait.accumulator;

        // === Advance phase (only while actually striding on the ground) ===
        if (phys.onGround && horizSpeed > 0.05f)
        {
            float speedFraction = std::clamp(horizSpeed / m_playerConfig.MOVE_SPEED, 0.0f, 3.0f);
            float rate = gait.strideRate * std::sqrt(speedFraction);
            if (phys.isCrouching) rate *= 0.625f;

            gait.accumulator = std::fmod(gait.accumulator + rate * 60.0f * dt, 1.0f);
        }
        else if (phys.isSwimming && horizSpeed > 0.5f)
        {
            constexpr float STROKES = 0.45f; // For each step on land
            gait.accumulator = std::fmod(gait.accumulator + gait.strideRate * STROKES * 60.0f * dt, 1.0f);

            const auto& input = m_entityManager.getInput(e);
            const bool isLeft = previousPhase > gait.accumulator;
            const bool isStroke = isLeft || (previousPhase < 0.5f && gait.accumulator >= 0.5f);
            if (isStroke && input.course().length() > 0.0f) m_seaSounds.stroke(isLeft, phys.isSprinting);
        }
        // else: phase holds steady — no striding while airborne or stationary.

        gait.lastPhase = previousPhase;

        // === Footstep events: edge-detect phase crossings ===
        if (horizSpeed > 1.0f && phys.onGround)
        {
            bool shouldStep = false;
            bool isLeft = false;

            if ((previousPhase > 0.8f && gait.accumulator < 0.2f) ||
                (previousPhase < 0.2f && gait.accumulator > 0.8f))
            {
                shouldStep = true; isLeft = true;
            }
            else if ((previousPhase < 0.45f && gait.accumulator >= 0.45f) ||
                     (previousPhase > 0.55f && gait.accumulator <= 0.55f))
            {
                shouldStep = true; isLeft = false;
            }

            if (shouldStep)
            {
                const std::string& soundName = isLeft ? "FootLeft" : "FootRight";
                float volume = phys.isSprinting ? 75.f : (phys.isCrouching ? 30.f : 45.f);

                // Feet splash in shallow water, and the deeper it is, the less of them there is to hear
                if (phys.waterDepth > 0.03f)
                {
                    const glm::dvec3 foot(t.pos.x, t.pos.y + phys.waterDepth, t.pos.z);
                    if (phys.waterDepth < 0.8f) m_splashes.splash(foot, 0.25f, std::min(horizSpeed * 0.35f, 3.5f));
                    m_seaSounds.wade(isLeft, phys.waterDepth, horizSpeed);
                    volume *= std::max(1.0f - phys.waterDepth / 0.6f, 0.0f);
                }
                if (volume > 0.0f)
                    AudioManager::Instance().sfx.playSound(Assets::Instance().getSound(soundName), volume);
            }
        }
    });
}

float OnFoot::eyeHeight() const
{
    return m_playerConfig.HEIGHT_OFFSET * (1.0f - m_crouchFactor * 0.45f) - STRETCHED_OUT * m_diveFactor;
}

void OnFoot::updateCamera(float dt, const Camera::Lens& lens)
{
    auto& camTransform = m_entityManager.getTransform(m_camera);
    auto& playerTransform = m_entityManager.getTransform(m_player);
    auto& playerPhysics = m_entityManager.getPhysics(m_player);
    auto& gait = m_entityManager.getGaitCycle(m_player);
    auto& cameraData = m_entityManager.getCamera(m_camera);

    // Smooth crouch transition
    float targetCrouch = playerPhysics.isCrouching ? 1.0f : 0.0f;
    m_crouchFactor += (targetCrouch - m_crouchFactor) * 8.0f * dt;
    m_crouchFactor = std::clamp(m_crouchFactor, 0.0f, 1.0f);

    // Eye height
    float eyeHeight = this->eyeHeight();

    sf::Vector3f headPos = playerTransform.pos + sf::Vector3f(0.f, eyeHeight, 0.f);

    // =========================================================================
    // UPGRADE: Pull direction vectors straight from the player's vector cache
    // =========================================================================
    sf::Vector3f forward = playerTransform.forward();
    sf::Vector3f right   = playerTransform.right();

    float horizontalSpeed = std::sqrt(
        playerTransform.velocity.x * playerTransform.velocity.x +
        playerTransform.velocity.z * playerTransform.velocity.z
    );

    float speedFraction = std::clamp(horizontalSpeed / std::max(m_playerConfig.MOVE_SPEED, 0.0001f), 0.0f, 3.0f);
    float moveFactor = std::clamp(speedFraction, 0.0f, 1.0f);
    float phase = gait.accumulator * 6.2831853f;

    // === Bob Parameters ===
    float baseFrequency = 1.0f;

    float t = std::clamp((speedFraction - 1.0f) / 2.0f, 0.0f, 1.0f); // 0 = walk, 1 = full sprint
    float lateral = gait.lateralMagnitude;
    float vertical = gait.bobMagnitude;
    float lateralAmplitude = lateral - (0.5f * lateral) * t;
    float verticalAmplitude = vertical + (1.0f * vertical) * t;

    if (playerPhysics.isCrouching)
    {
        lateralAmplitude  *= (1.0f - m_crouchFactor * 0.45f);
        verticalAmplitude *= (1.0f - m_crouchFactor * 0.55f);
    }

    lateralAmplitude *= 0.85f;

    float lateralBob  = std::sin(phase * baseFrequency) * lateralAmplitude * moveFactor;
    float verticalBob = std::sin(phase * baseFrequency * 1.65f) * verticalAmplitude * moveFactor;

    sf::Vector3f targetBob = right * lateralBob + sf::Vector3f(0.f, verticalBob, 0.f);
    m_cameraBobOffset += (targetBob - m_cameraBobOffset) * m_bobLag;

    // =========================================================================
    // UPGRADE: Update position, match orientation, and automate the dirty state
    // =========================================================================
    camTransform.pos = headPos - (forward * m_playerConfig.EYE_OFFSET) + m_cameraBobOffset;

    // Close to the water, less of it may be cut away in front of the eyes
    cameraData.nearPlane = lens.nearPlane;
    if (playerPhysics.waterDepth > 0.0f)
    {
        constexpr float NEAREST = 0.2f; // Metres
        const float sea = m_land.seaAt(camTransform.pos.x, camTransform.pos.z).height;
        if (m_isDiving)                                       m_eyesUnder = true;
        else if (camTransform.pos.y >= sea + EYES_ABOVE_SEA)  m_eyesUnder = false;

        // Waves lift the eyes of a swimmer. Whoever dives slips out from under that lift
        m_eyeLift = m_eyesUnder ? m_eyeLift * std::exp(-4.0f * dt) : std::max(sea + EYES_ABOVE_SEA - camTransform.pos.y, 0.0f);
        camTransform.pos.y += m_eyeLift;

        // Even less while they pass through the surface
        constexpr float PASSING = 0.08f;
        const float above    = camTransform.pos.y - sea;
        cameraData.nearPlane = glm::mix(std::min(NEAREST, lens.nearPlane), lens.nearPlane, glm::smoothstep(0.6f, 1.4f, above));
        cameraData.nearPlane = glm::mix(std::min(PASSING, lens.nearPlane), cameraData.nearPlane, glm::smoothstep(0.1f, 0.3f, std::abs(above)));
    }
    else
    {
        m_eyeLift   = 0.0f;
        m_eyesUnder = false;
    }
    
    // Instead of assigning individual angles, copy the entire rotation basis!
    // If you haven't exposed a direct setter for the underlying quaternion yet, 
    // you can add `void setOrientation(const glm::quat& q) { m_orientation = q; m_isDirty = true; }`
    camTransform.setOrientation(playerTransform.orientation());

    // FOV scales continuously with speed rather than snapping on sprint state
    float targetFov = lens.fovY + 0.14f * (speedFraction / 3.0f);
    targetFov -= m_crouchFactor * 0.05f;
    cameraData.fovY += (targetFov - cameraData.fovY) * 0.12f;
}

void OnFoot::giveUp()
{
    auto& stance = m_entityManager.getPhysics(m_player);
    stance.onGround   = stance.isCrouching = stance.isSprinting = stance.isSwimming = false;
    stance.waterDepth = 0.0f;
    m_isDiving        = m_eyesUnder = false;
    m_crouchFactor    = m_diveFactor = m_eyeLift = 0.0f;
    m_cameraBobOffset = { 0.0f, 0.0f, 0.0f };
}
