/**
 * @file CharacterSelect.h
 * @brief The start of a new game: the characters stand side by side in the world, and the player picks one.
 */

#pragma once
#include "ecs/EntityManager.hpp"
#include "environment/CharacterControl.h"

#include <SFML/System/Vector2.hpp>
#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>

class Renderer2D;

/**
 * @brief Knows who is chosen, what they all do meanwhile, where the camera stands, and draws the names.
 *
 * The characters themselves are ordinary ones that belong to the scene, so they stand in the real landscape.
 */
class CharacterSelect {
public:
    struct Candidate {
        int              kind = 0; ///< Index in characters.json.
        SoAEntityHandle  entity;
        std::string      name;     ///< As shown, in UTF-8.
        std::string      nickname; ///< Likewise, or empty.
        glm::vec2        spot{ 0.0f }; ///< Where it stands, as world X and Z.
        CharacterControl control;
    };

    static constexpr float SPACING  = 1.75f; ///< Metres between two of them.
    static constexpr float DISTANCE = 4.8f;  ///< Metres from the camera, on a wide screen.

    /**
     * @param candidates From left to right, as the camera sees them.
     * @param centre On the ground, in the middle of them.
     * @param towards Level direction from there to the camera.
     */
    void begin(std::vector<Candidate> candidates, const glm::vec3& centre, glm::vec2 towards);

    bool hasBegun() const { return !m_candidates.empty(); }
    std::vector<Candidate>& candidates() { return m_candidates; }
    int  chosen() const { return m_chosen; }

    void step(int by);  ///< To the right, or with less than 0 to the left. Goes round at the ends.
    void choose(int index);
    void confirm();     ///< The game starts with this one, in a moment.
    bool isConfirmed() const { return m_sinceConfirmed >= 0.0f; }
    bool closesCurtain() const { return m_sinceConfirmed > 0.45f; }

    void update(float dt);

    CharacterControl::Wish wish(int index, const glm::vec3& position) const;
    glm::vec3 lookTarget(int index, const std::function<glm::vec3(int)>& positionOf) const;

    glm::vec3 cameraPosition(float aspect) const;
    glm::quat cameraOrientation(const glm::vec3& position) const; ///< From where it really is, as the ground may be in the way.

    /// Which one is at a place on the screen, or -1.
    int at(sf::Vector2f pixel, sf::Vector2u size, const glm::mat4& viewProjection) const;

    /// Names below their feet, and which keys to use.
    void draw(Renderer2D& renderer, sf::Vector2u size, const glm::mat4& viewProjection) const;

private:
    glm::vec2 right() const { return { m_towards.y, -m_towards.x }; } ///< As the camera sees it.
    glm::vec3 lookPoint() const;

    std::vector<Candidate> m_candidates;
    glm::vec3 m_centre{ 0.0f };
    glm::vec2 m_towards{ 0.0f, 1.0f };
    int   m_chosen         = 0;
    float m_sinceChosen    = 0.0f;
    float m_sinceConfirmed = -1.0f; ///< Seconds, or negative.
    float m_pan            = 0.0f;  ///< Metres the camera has moved towards the chosen one.
};
