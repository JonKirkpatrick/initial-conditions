/**
 * @file Vehicle.h
 * @brief What everything that a character can drive has in common.
 */

#pragma once
#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string_view>
#include <vector>

/**
 * @brief Something to climb into and drive. It knows nothing about who drives it, so there can be any number.
 */
class Vehicle {
public:
    struct Joint {
        glm::vec3 position; ///< World.
        glm::quat rotation;
    };

    /// One object of the model.
    struct PlacedPart {
        glm::vec3 pivot; ///< What it turns about, in the model.
        Joint     joint; ///< Where that is now, and which way it is turned.
    };

    /// What the driver asks for.
    struct Wish {
        glm::vec2 way{ 0.0f };           ///< To the right and ahead, no longer than 1.
        glm::vec2 facing{ 0.0f, -1.0f }; ///< World X and Z the driver looks in.
        float     aim  = 0.0f;           ///< Radians upwards.
        bool      run  = false;
        bool      jump = false;
        bool      dive = false;
        bool      stop = false;          ///< Come to a halt and stay there.
        bool      open = false;          ///< Someone gets in or out.
        bool      byHand = false;        ///< An aeroplane goes where the stick takes it, instead of where the driver looks.
        glm::vec2 stick{ 0.0f };         ///< Then: to the right, and pulled back.
        float     rudder = 0.0f;         ///< Then: to the right, from -1 to 1.
    };

    /// The surface of the sea at one place.
    struct Sea {
        float     height;
        glm::vec3 velocity; ///< Of the water.
    };

    /// What it moves on and runs into.
    struct World {
        std::function<float(float x, float z)>     height;
        std::function<glm::vec3(float x, float z)> normal;
        /// Moves a circle of radius() over the ground from one place towards another, and returns where it gets to.
        std::function<glm::vec2(glm::vec2 from, glm::vec2 to, float dt, glm::vec3& velocity)> slide;
        float seaLevel = -1.0e9f;
        std::function<Sea(float x, float z)> sea; ///< With its waves. Only what can float needs it.
    };

    /// A foot that came down.
    struct Step {
        glm::vec3 place;
        bool      isLeft;
        float     force; ///< 0 to 1.
    };

    /// Something about it that disturbs the water.
    struct Stir {
        glm::vec3 place;
        float     size;     ///< Metres.
        float     speed;    ///< Metres per second.
        bool      isSplash; ///< With drops. Otherwise it only leaves a ring.
    };

    /// Where the right hand of the driver holds on. The left one does the same on the other side.
    struct Grip {
        glm::vec3        place{ 0.0f };             ///< In the model.
        glm::vec3        way{ 0.0f, 0.0f, -1.0f };  ///< Where the hand points.
        std::string_view part;                      ///< The object of the model that it holds, if that moves.
    };

    /// What does not change about it. Places are given in the model, which faces -Z.
    struct Build {
        float     radius;           ///< Metres of room it needs around its centre, or around either end if it is long.
        float     height;           ///< Metres, with the driver.
        glm::vec2 reach;            ///< Metres from its middle to its side and to its front.
        glm::vec3 seat;             ///< Underneath whoever sits in it.
        glm::vec3 eyes;             ///< Where the camera goes.
        glm::vec3 lamp;
        bool      turnsToLook;      ///< Goes where the driver looks. Otherwise it is steered, and they can look around.
        bool      shovesOrbs;       ///< Too fast to be stopped by them.
        bool      floats = false;   ///< A boat, with a cabin that keeps the sea out. It never quite lies still.
        bool      flies  = false;   ///< Climbs and dives to where the driver looks.
        float     door   = 0.0f;    ///< Metres behind its middle where one gets out to the side.
        Grip      grip{};
    };

    /// How its engine sounds.
    struct Voice {
        float volume = 0.0f; ///< 0 to 1.
        float pitch  = 1.0f;
    };

    virtual ~Vehicle() = default;

    virtual void update(const Wish& wish, const World& world, float dt) = 0;

    virtual glm::vec3 position()  const = 0; ///< On the ground below it.
    virtual glm::vec3 velocity()  const = 0;
    virtual glm::vec2 heading()   const = 0;
    virtual bool      isInAir()   const = 0;
    virtual bool      isResting() const = 0; ///< Nothing about it moves any more.
    virtual Joint     body()      const = 0; ///< Where the origin of the model is.

    /// Where an object of the model is. Those it does not know go along with the body.
    virtual PlacedPart part(std::string_view name) const = 0;

    /// Something heavy runs into it. Moves it by some metres and changes its speed.
    virtual void bump(const glm::vec3& shift, const glm::vec3& change) = 0;

    /// Whether its driver can get out.
    virtual bool canLeave() const { return !isInAir() && glm::length(velocity()) < 0.3f; }

    /// 0 if whoever gets in or out would hit a closed canopy, 1 if nothing is in the way.
    virtual float opening() const { return 1.0f; }

    virtual bool  isAfloat() const { return m_build.floats; }

    /// Radians to the right that the keys turned it during the last update(), for what is steered by looking as well.
    virtual float steered() const { return 0.0f; }

    virtual float depth() const { return 0.0f; } ///< Metres that a boat is below the surface.
    virtual float sway()  const { return 0.0f; } ///< Metres it is above its usual height for a moment.
    virtual Voice voice() const { return {}; }

    const Build&             build() const { return m_build; }
    const std::vector<Step>& steps() const { return m_steps; } ///< During the last update().
    const std::vector<Stir>& stirs() const { return m_stirs; } ///< During the last update().

    /// World position of a point given in the model, on the body.
    glm::vec3 onBody(const glm::vec3& point) const
    {
        const Joint joint = body();
        return joint.position + joint.rotation * point;
    }

protected:
    explicit Vehicle(const Build& build) : m_build(build) {}

    Build             m_build;
    std::vector<Step> m_steps;
    std::vector<Stir> m_stirs;
};
