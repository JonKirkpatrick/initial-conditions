/**
 * @file Figures.h
 * @brief The characters that are models with arms and legs.
 */

#pragma once

#include "ecs/SoAEntityManager.hpp"
#include "environment/CharacterControl.h"
#include "environment/Figure.h"
#include "renderer/EyePass.h"
#include "renderer/Model.h"

#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class EntityManager;
class Land;
class Characters;

/**
 * @brief Gives characters a body that moves the way they do, and draws it. bin/characters.json says what kinds there are.
 *
 * The characters themselves are entities that belong to Characters, and there can be any number of each kind.
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class Figures
{
public:
    /** @brief One sort of character. */
    struct Kind
    {
        std::string  name;
        std::string  title;          ///< The name to show, in UTF-8.
        std::string  nickname;       ///< Likewise, or empty.
        float        radius = 0.43f; ///< Metres, of the ball that carries it.
        const Model* model = nullptr;
        CharacterControl::Settings moves;
        Figure::Settings           body;
        Figure::Frame              frame;
        EyePass::Pair              eyes;
        std::vector<int>           parts; ///< For each object of the model, which part it is, or -1.
        std::unique_ptr<ModelHerd> herd;
        std::unique_ptr<ModelHerd> inside; ///< Only the arms and legs of one, for the view through its eyes.
        std::vector<float>         distances; ///< Of those that are drawn, the nearest first.
    };

    /** @brief Someone to draw, and who moves them. */
    struct Member
    {
        SoAEntityHandle             entity;
        const CharacterControl*     control;
        std::optional<Figure::Seat> seat;
    };

    /** @param entities,land,characters All of them must outlive it. */
    Figures(EntityManager& entities, const Land& land, Characters& characters, const std::string& path = "./characters.json");
    ~Figures();

    Figures(const Figures&) = delete;
    Figures& operator=(const Figures&) = delete;

    const std::vector<Kind>& kinds() const { return m_kinds; } ///< In the order of the file.

    /** @brief The index of a kind, by its name in the file. */
    std::optional<int> find(const std::string& name) const;

    /**
     * @brief Poses everyone, and gets them ready for drawing.
     * @param members All there are.
     * @param inside Whose eyes the camera looks through, if anyone's.
     */
    void update(float dt, const std::vector<Member>& members, const glm::vec3& camera, const std::optional<SoAEntityHandle>& inside);

    /** @brief The body of a character, or `nullptr` if it has none, or none yet. */
    const Figure* of(SoAEntityHandle character) const;

    /** @brief Between the eyes, and which way the head is turned. */
    std::optional<Figure::Joint> face(SoAEntityHandle character) const;

    void draw() const;                    ///< With the current program.
    void drawShadows(float reach) const;  ///< Likewise, for those within some metres of the camera.
    void drawEyes() const;                ///< With a program of its own.

private:
    /** @brief The body of one character. */
    struct Body
    {
        SoAEntityHandle entity;
        int             kind;
        Figure          figure;
        float           distance = 0.0f; ///< Metres from the camera.
    };

    void load(const std::string& path);
    void collect(const std::optional<SoAEntityHandle>& inside);
    static void drawHerd(const ModelHerd& herd, const std::vector<float>& distances, float reach);

    EntityManager&    m_entityManager;
    const Land&       m_land;
    Characters&             m_characters;
    std::vector<Kind> m_kinds;
    std::vector<Body> m_bodies;
    int               m_insideKind = -1; ///< Of the one whose eyes the camera looks through.
    EyePass           m_eyes;
};
