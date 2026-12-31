/**
 * @file CharacterControl.h
 * @brief Turns what a player wants into the hops or steps, jumps and rolls of a character.
 */

#pragma once
#include "environment/OrbPhysics.h"

/**
 * @brief Steers one orb of the simulation, in place of OrbBehaviour.
 *
 * It hops where it is told to go, and tucks itself in to roll, just like orbs do by themselves. One with legs walks instead,
 * and a hill does the work when it rolls. One with a springy cap gets onto that instead of rolling, and bounces high.
 * One with wings opens them instead, and glides.
 * Holds nothing but the state of its own orb, so there can be any number of them.
 */
class CharacterControl {
public:
    /// What the player asks for.
    struct Wish {
        glm::vec2 way{ 0.0f }; ///< World X and Z to go to, no longer than 1.
        bool      jump = false; ///< Held down.
        bool      roll = false; ///< Likewise.
        glm::vec2 facing{ 0.0f }; ///< Direction to look in, whichever way it goes. Without one it looks where it goes.
        bool      run    = false; ///< Faster than usual.
        bool      crouch = false; ///< Held down. In the water it dives.
    };

    /// Metres and seconds.
    struct Settings {
        float hopSpeed  = 5.5f;  ///< Over the ground.
        float hopKick   = 2.4f;  ///< Upwards, at the start of every hop.
        float jumpKick  = 6.2f;  ///< The same for a jump, if the key is held.
        float airGrip   = 20.0f; ///< Change of speed in the air, per second.
        float rollSpeed = 11.0f; ///< On the flat. Downhill there is no limit.
        float rollPush  = 9.0f;  ///< Gain in speed per second.
        float swimSpeed = 2.4f;
        float runFaster = 1.45f; ///< Times its speed, when it runs.
        float crouched  = 0.4f;  ///< The same when it crouches.
        float diveSpeed = 2.2f;  ///< Straight down, and up again.

        // Of one with legs
        bool  walks       = false;
        float walkGrip    = 38.0f; ///< Change of speed on the ground, per second.
        float slowing     = 13.0f; ///< The same while it goes faster than it can walk, as after a roll.
        float rollStart   = 5.0f;  ///< Speed it throws itself into a roll with.
        float rollSteer   = 6.0f;  ///< Change of speed to either side in a roll, per second. It hardly has a say.
        float rollDownhill = 0.6f; ///< How much more than its weight a hill pulls it down.

        // Of one with a springy cap, which bounces on that instead of rolling
        bool  springs    = false;
        float flipKick   = 3.0f;  ///< Upwards, to get over onto the cap from standing.
        float springKick = 9.0f;  ///< The same off the cap, at least.
        float springMost = 12.0f; ///< And at most.
        float springGain = 1.2f;  ///< How much faster it goes up than it came down.
        float springTime = 0.14f; ///< Seconds the cap is pressed together.

        // Of one with wings, which glides on those instead of rolling
        bool  glides     = false;
        float leapKick   = 6.6f;  ///< Upwards, to get into the air from standing.
        float glideFall  = 1.8f;  ///< Speed it comes down at.
        float glideSpeed = 10.0f; ///< Over the ground.
        float glideGrip  = 8.0f;  ///< Change of that, per second.
    };

    /**
     * @brief Pushes the orb the way it should go. Call once per frame, before OrbPhysics::update().
     * @param ground Direction straight out of the ground below the orb.
     */
    void update(OrbPhysics& physics, int index, const Wish& wish, const glm::vec3& ground,
                const OrbPhysics::Water::Surface& water, float dt);

    /// Starts afresh, facing a direction.
    void reset(glm::vec2 heading);

    bool isRolling()  const { return m_isRolling; }
    bool isSwimming() const { return m_isSwimming; }
    bool isDiving()   const { return m_isDiving; }  ///< Below the surface, and staying there.
    bool isCrouching() const { return m_isCrouching; }
    bool isGliding()  const { return m_isGliding; } ///< With its wings open.
    bool isOnCap()    const { return m_isOnCap; }   ///< Upside down, or about to be.
    bool isPressed()  const { return m_isPressed; } ///< The cap is on the ground, and about to spring up.
    bool hasHopped()  const { return m_hasHopped; } ///< During the last update(). Jumps count as well.
    bool isOnGround() const { return m_sinceGround < 0.1f && m_sincePush > 0.1f; } ///< Or left it only just now, without a jump.
    glm::vec2 heading() const { return m_heading; } ///< Where it faces, as world X and Z.

    Settings settings;

private:
    void hop(OrbPhysics& physics, int index, const Wish& wish, const glm::vec3& ground, float dt);
    void walk(OrbPhysics& physics, int index, const Wish& wish, const glm::vec3& ground, float dt);
    void roll(OrbPhysics& physics, int index, const Wish& wish, float dt);
    void tumble(OrbPhysics& physics, int index, const Wish& wish, const glm::vec3& ground, float dt);
    void flip(OrbPhysics& physics, int index);
    void spring(OrbPhysics& physics, int index, const Wish& wish, const glm::vec3& ground, float dt);
    void glide(OrbPhysics& physics, int index, const Wish& wish, float dt);
    void steerInAir(OrbPhysics& physics, int index, const Wish& wish, float dt);
    float speedUp(const OrbBody& body, float climb) const; ///< How fast it goes there, for metres up per metre ahead.
    void swim(OrbPhysics& physics, int index, const Wish& wish, const OrbPhysics::Water::Surface& water, float dt);
    void dive(OrbPhysics& physics, int index, const Wish& wish, const OrbPhysics::Water::Surface& water, float dt);
    void jump(OrbPhysics& physics, int index, float upwards);

    static constexpr float LONG_AGO = 1000.0f;

    glm::vec2 m_heading{ 0.0f, -1.0f };
    bool  m_isRolling   = false;
    bool  m_isSwimming  = false;
    bool  m_isDiving    = false;
    bool  m_isCrouching = false;
    float m_pace        = 1.0f;     ///< Times its usual speed that it wants to go now.
    bool  m_isHopping   = false;    ///< In the air because of a hop, so it may still jump.
    bool  m_startsRoll  = false;    ///< Still has to throw itself into it.
    bool  m_isJumping   = false;    ///< On its way up, and the key is still down.
    bool  m_hasHopped   = false;
    bool  m_jumpWasHeld = false;
    bool  m_isOnCap     = false;
    bool  m_isGliding   = false;
    bool  m_hasSprung   = false;    ///< At least once since it got onto its cap.
    bool  m_isPressed   = false;
    bool  m_rollWasHeld = false;
    float m_sinceFlip   = 0.0f;     ///< Seconds since it turned over onto its cap.
    float m_pressedFor  = 0.0f;     ///< Seconds.
    float m_fall        = 0.0f;     ///< Metres per second downwards, just before it landed.
    glm::vec2 m_carried{ 0.0f };    ///< Speed over the ground that it keeps from one bounce to the next.
    float m_sinceAsked  = LONG_AGO; ///< Seconds since the jump key went down, unless it has jumped since.
    float m_sincePush   = LONG_AGO; ///< Seconds since it last kicked off.
    float m_sinceGround = 0.0f;     ///< Seconds since something last held it up.
    float m_afloat      = 0.0f;     ///< Seconds it has been swimming, for the strokes.
};
