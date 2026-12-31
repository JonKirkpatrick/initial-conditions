/**
 * @file FollowCamera.h
 * @brief Follows a character from behind, as in a 3D platform game.
 *
 * It is a cameraman with a pace of its own: it watches what the character does, and the player can only ask it
 * to go higher, lower, closer or further away. When the character turns, it takes its time to come round behind.
 *
 * It can also leave going round the character to the player. Then it stays on the side where they put it, until the
 * character has been on its way for a while: it drifts back behind it, unless that comes towards it.
 */

#pragma once
#include <array>
#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

class FollowCamera {
public:
    /// What it follows.
    struct Subject {
        glm::dvec3 position;           ///< Centre of the character.
        glm::vec3  velocity;
        glm::vec2  heading;            ///< Where it faces, as world X and Z.
        bool       supported = false;  ///< Stands on something, or floats.
        float      flying    = 0.0f;   ///< 0 to 1: how much it looks along the flight instead of over the land.
        float      climb     = 0.0f;   ///< Radians upwards that it flies.
        float      hurry     = 1.0f;   ///< Times its usual pace that the camera comes round.
        float      under     = 0.0f;   ///< 0 to 1: how far the camera should go below the surface with it.
    };

    /// What it must not end up in.
    struct World {
        std::function<float(float x, float z)>         floor;   ///< Height of the land or the sea. Of the land alone, for a diver.
        std::function<bool(const glm::vec3&, float)>   isSolid; ///< Whether a sphere touches a prop.
        std::function<float(float x, float z)>         surface; ///< Height of the sea. Only needed for divers.
    };

    /// One way of filming. All of them can be zoomed.
    struct Style {
        const char* name;
        float distance; ///< Metres it would like to keep.
        float pitch;    ///< Radians, upwards, on level ground.
        float swing;    ///< Radians per second it turns at most, to get behind the character. 0 = keeps its direction.
        float headRoom; ///< Metres above the centre of the character that it looks at.
    };

    std::array<Style, 5> styles{ {
        { "Far",    20.0f, -0.148f, 1.1f, 0.35f }, // The one to play with. The others are for trying things out
        { "Chase",  5.0f,  -0.25f, 1.1f, 0.35f },
        { "Close",  3.0f,  -0.18f, 1.6f, 0.75f },
        { "High",   10.0f, -0.80f, 0.6f, 0.35f },
        { "Steady", 8.0f,  -0.34f, 0.0f, 0.35f },
    } };
    int   style = 0;
    float scale = 1.0f; ///< Share of the style's distance, set by zooming.

    /// Asks it to sink lower behind the character, or with less than 0 to look down on it more. In radians.
    void tilt(float lower);

    /// Moves closer or further away, by so many clicks of the wheel.
    void zoom(float clicks);

    bool orbits  = false; ///< The player decides from which side it looks, not the character.
    float drift  = 0.5f;  ///< Radians per second at most that it goes back behind the character by itself, while it orbits. 0 = never.
    bool focuses = false; ///< Goes closer for as long as this is set.

    /// Goes round the character, by radians clockwise. Only while it orbits.
    void orbit(float clockwise);

    /// Comes round behind the character. Only while it orbits.
    void recentre(glm::vec2 heading);

    /// Starts behind the character, looking in a direction, without gliding there.
    void place(const Subject& subject, const glm::quat& orientation);

    void update(const Subject& subject, const World& world, float dt);

    glm::vec3 position()    const { return m_position; }
    glm::quat orientation() const { return m_orientation; } ///< From where it is to the character.
    glm::quat aim()         const; ///< Where it would like to look. The same, unless something is in the way.
    glm::vec2 ahead()       const; ///< Level direction it looks in, as world X and Z.
    float     nearestSight() const { return m_nearest; } ///< Metres. Anything closer may be cut away.

private:
    glm::vec3 m_focus{ 0.0f };    ///< Point it looks at.
    float     m_ground = 0.0f;    ///< Height of the ground or the sea below that, smoothed.
    float     m_above  = 0.0f;    ///< Metres the point is above it, without the hops.
    bool      m_starts = true;    ///< Those two are still to be found.
    glm::vec3 m_position{ 0.0f };
    glm::quat m_orientation{ 1.0f, 0.0f, 0.0f, 0.0f };
    float m_yaw       = 0.0f;     ///< Radians, counter-clockwise from north.
    float m_pitch     = -0.25f;   ///< Radians, upwards.
    float m_reach     = 5.0f;     ///< Metres it is away now.
    float m_tilt      = 0.0f;     ///< Radians the player has it tilted up from its style.
    float m_tiltPace  = 0.0f;     ///< Radians per second that changes now.
    float m_tiltGoal  = 0.0f;     ///< What the player asked for.
    float m_pitchPace = 0.0f;     ///< Radians per second it tilts now.
    float m_reachPace = 0.0f;     ///< Metres per second it moves away now.
    float m_turning   = 0.0f;     ///< Radians per second it swings round now.
    float m_nearest   = 1.0f;
    float m_round     = 0.0f;     ///< Radians that it still has to go round, as the player asked, counter-clockwise.
    float m_roundPace = 0.0f;     ///< Radians per second that changes now.
    float m_sinceRound = 0.0f;    ///< Seconds since the player last took it round.
    float m_drifting  = 0.0f;     ///< Radians per second that it drifts back now.
    bool  m_recentres = false;    ///< On its way back behind the character.
};
