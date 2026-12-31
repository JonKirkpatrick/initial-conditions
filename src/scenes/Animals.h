/**
 * @file Animals.h
 * @brief The animals that live on the land.
 */

#pragma once

#include "ecs/ComponentTypes.hpp"
#include "environment/Bird.h"
#include "environment/EyeBehaviour.h"
#include "environment/Hare.h"
#include "environment/Quadruped.h"
#include "renderer/Model.h"
#include "renderer/OrbInstanceBuffer.h"

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <random>
#include <string>
#include <string_view>
#include <vector>

class CollisionWorld;
class Land;

/**
 * @brief Brings animals into the world, lets them live there, and draws them. bin/animals.json says what kinds there are.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class Animals
{
public:
    static constexpr float SEEN = 400.0f; ///< Metres. Further off an animal is only a few pixels, and is left out.

    /** @param land,collision Both must outlive it. */
    Animals(const Land& land, const CollisionWorld& collision, const std::string& path = "./animals.json");
    ~Animals();

    Animals(const Animals&) = delete;
    Animals& operator=(const Animals&) = delete;

    /** @brief One sort of animal. */
    struct Kind
    {
        std::string    name;
        const Model*   model = nullptr;
        int            species = 0;      ///< For the colours of its eyes.
        enum class Moves { Hops, Walks, Flies } moves = Moves::Walks; ///< As a hare, a quadruped or a bird does.
        Animal::Habits habits;
        Hare::Frame         hare;
        Quadruped::Frame    frame;
        Quadruped::Settings legs;
        Bird::Frame         birdFrame;
        Bird::Settings      bird;
        glm::vec3      eye{ 0.0f };      ///< Middle of the right one, in the model.
        float          eyeRadius = 0.08f;
        float          eyeOutward = 0.55f; ///< Radians each eye faces away from the way ahead.
        glm::vec3      lids{ 1.0f };     ///< Colour, as the fur around the eyes.
        int            group = 1;        ///< How many keep together.
        float          from = 14.0f, to = 70.0f; ///< Metres from the start at which they live.
        std::vector<glm::vec3> joints;   ///< What each part turns about, in the model.
        std::vector<int>       parts;    ///< For each object of the model, which part it is, or -1.
        std::unique_ptr<ModelHerd> herd;
        std::vector<float> distances;    ///< Of those that are drawn, the nearest first.

        float radius() const; ///< Metres of room it needs around its middle.
        float height() const; ///< Metres.
    };

    /** @brief One animal. */
    struct Resident
    {
        std::unique_ptr<Animal> animal;
        int   kind = 0;
        CEyes eyes;
        float distance = 0.0f; ///< Metres from the camera.
    };

    /** @brief Spreads some around a place, as soon as the land there has loaded. */
    void scatter(std::string_view kind, int count, glm::vec2 centre);

    /** @brief Puts some in rows ahead of a place, facing it. */
    void drop(std::string_view kind, int count, glm::vec2 place, glm::vec2 ahead);

    /** @brief Brings one in at the nearest place that has room, a few metres away at most. `nullptr` if there is none. */
    Resident* settle(std::string_view kind, glm::vec2 place, glm::vec2 heading);

    /** @brief Takes all of a kind out of the world. */
    void remove(std::string_view kind);

    /**
     * @brief Learns a kind from an entry as in animals.json. One with the same name is replaced, and those that live leave.
     * @return `false` if something is missing in it. Its model and its species have to be in the assets already.
     */
    bool learn(const nlohmann::json& entry);

    /** @brief Makes one, without bringing it into the world. */
    std::unique_ptr<Animal> make(const Kind& kind, glm::vec2 place, glm::vec2 heading, std::uint32_t seed) const;

    /** @brief What they take notice of. */
    struct View
    {
        glm::vec3 feet;     ///< Of the player.
        glm::vec3 face;     ///< Of the player.
        glm::vec3 camera;
        float     daylight; ///< 0 at night, 1 in full daylight.
    };

    /** @brief Moves those that are near enough for it to show, and gets all of them ready for drawing. */
    void update(float dt, const View& view);

    /**
     * @brief Draws them with the current program.
     * @param reach Metres from the camera.
     */
    void draw(float reach = SEEN) const;

    /** @brief Draws their eyes, with a program of its own. */
    void drawEyes() const;

    std::vector<Resident>&       all()       { return m_residents; }
    const std::vector<Resident>& all() const { return m_residents; }
    const std::vector<Kind>&     kinds() const { return m_kinds; }

private:
    static constexpr std::size_t MOST_EYES = 2048;

    /** @brief Animals that keep together, and still need a place. */
    struct Waiting { int kind; int count; glm::vec2 centre; int tries; };

    void load(const std::string& path);
    int  kindCalled(std::string_view name) const; ///< -1 if there is none.
    void placeWaiting();
    bool isRoomAt(glm::vec2 place, const Kind& kind) const;
    void add(int kind, glm::vec2 place, glm::vec2 heading);
    Animal::World worldFor(const Animal* animal) const; ///< Without the player.
    glm::vec2 aroundOthers(const Animal& animal, glm::vec2 from, glm::vec2 to) const;
    void updateEyes(Resident& resident, const View& view, float dt);
    void collectForDrawing();
    void buildEyeball();

    const Land&           m_land;
    const CollisionWorld& m_collision;
    std::mt19937          m_rng{ 1497 };
    std::vector<Kind>     m_kinds;
    std::vector<Waiting>  m_waiting;
    std::vector<Resident> m_residents;
    std::vector<const Animal*> m_big; ///< Those that others walk around.
    EyeBehaviour          m_eyeBehaviour;
    std::vector<ModelInstance> m_places;

    GLuint  m_eyeProgram;
    GLuint  m_eyeVAO = 0, m_eyeVBO = 0, m_eyeEBO = 0;
    GLsizei m_eyeIndexCount = 0;
    std::vector<OrbData> m_eyeData;
    OrbInstanceBuffer    m_eyeInstances{ MOST_EYES };
};
