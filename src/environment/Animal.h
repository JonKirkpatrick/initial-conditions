/**
 * @file Animal.h
 * @brief What all animals share: where they are, what they want, and what they are afraid of.
 */

#pragma once
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <random>
#include <span>

/**
 * @brief Decides what one animal does. How it moves, and what that looks like, is up to each kind.
 */
class Animal {
public:
    /// Where a part of the model is now.
    struct Joint {
        glm::vec3 position{ 0.0f };
        glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
        float     scale = 1.0f;
        float     stretch = 1.0f; ///< Along its own X axis, on top of that.
    };

    /// Metres.
    struct Habits {
        float notices  = 13.0f; ///< Distance at which it stops grazing and watches.
        float scares   = 6.0f;  ///< Distance at which it runs.
        float safe     = 24.0f; ///< Distance at which it stops running.
        float roams    = 18.0f; ///< How far it goes from its home.
        float nearest  = 2.5f;  ///< Distance it goes at a time.
        float furthest = 10.0f;
        float highest  = 1.0e9f; ///< Above the sea at which it lives. Low for those that like the shore.
        float grazes   = 0.6f;  ///< How often it puts its head down when it gets somewhere, 0 to 1.
    };

    /// What it moves on, and what it is afraid of.
    struct World {
        std::function<float(float x, float z)> height;
        /// Moves a circle of its radius() over the ground from one place towards another, and returns where it gets to.
        std::function<glm::vec2(glm::vec2 from, glm::vec2 to, float dt)> slide;
        float seaLevel = -1.0e9f;
        std::optional<glm::vec3> threat; ///< Feet of the player.
        /// Whether nothing solid is within its radius() of a point. Everywhere is clear without it.
        std::function<bool(const glm::vec3& point)> isClear;
        /// Height of the water at a place, for lakes and rivers. Without it there is only the sea.
        std::function<float(float x, float z)> water;
        float waterAt(glm::vec2 place) const { return water ? water(place.x, place.y) : seaLevel; }
    };

    enum class Doing { Resting, Grazing, Watching, Going, Fleeing, Flying };

    virtual ~Animal() = default;

    virtual void update(const World& world, float dt) = 0;

    /// Sends it somewhere. It gives up if it can't get there, or if it is frightened on the way.
    void goTo(glm::vec2 place);

    const glm::vec3& position() const { return m_position; } ///< On the ground below it, or at its feet while it flies.
    glm::vec2        heading()  const;
    Doing            doing()    const { return m_doing; }

    virtual std::span<const Joint> joints() const = 0; ///< In the order of the part names of its kind.
    virtual const Joint& head()   const = 0;
    virtual float        radius() const = 0; ///< Metres of room it needs around its middle.
    virtual float        height() const = 0; ///< Metres.

    /// World position of a point given in the model, on its head.
    glm::vec3 onHead(const glm::vec3& point) const;

    Habits habits;

protected:
    /// @param neck What the head turns about, in the model.
    Animal(const Habits& habits, const glm::vec3& neck, glm::vec2 place, glm::vec2 heading, std::uint32_t seed, const World& world);

    /// Somewhere to stand, near where it is: dry, and not up or down a cliff.
    bool  isGood(glm::vec2 place, const World& world) const;
    void  think(const World& world, float dt);
    float random(float low, float high);

    std::mt19937 m_rng;
    glm::vec3    m_position;
    float        m_yaw;               ///< Radians, counter-clockwise from north.
    glm::vec2    m_home;              ///< World X and Z it stays around.
    float        m_age = 0.0f;        ///< Seconds.

    Doing     m_doing = Doing::Resting;
    float     m_wait  = 0.0f;         ///< Seconds until it thinks of something else.
    glm::vec2 m_goal{ 0.0f };
    float     m_tries = 0.0f;         ///< Seconds it has been on its way there.
    float     m_arrives   = 0.7f;     ///< Metres from there at which it stops.
    float     m_wantedYaw = 0.0f;

private:
    void wander(const World& world);

    glm::vec3 m_neck;
    float     m_dodge     = 0.0f;     ///< Radians off the straight way while it flees.
    float     m_dodgeTime = 0.0f;
};
