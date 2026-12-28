/**
 * @file ShoreMap.h
 * @brief How far it is to the nearest shore, and which way, for the waves that run up to it.
 */

#pragma once

#include <GL/glew.h>
#include <functional>
#include <future>
#include <glm/glm.hpp>
#include <vector>

/**
 * @brief A square map around the camera, worked out again in the background as the camera moves on.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class ShoreMap
{
public:
    static constexpr float FURTHEST = 160.0f; ///< Metres. Further from shore than this all counts the same.

    struct Shore
    {
        glm::vec2 away;     ///< Rise of the distance per metre along X and Z. Shorter than 1 between two shores.
        float     distance; ///< Metres from the waterline, below 0 on land.
        float     exposure; ///< Share of the ocean's swell that gets here, from 0 to 1.
    };

    using HeightQuery = std::function<float(float x, float z)>;

    ShoreMap();
    ~ShoreMap();

    ShoreMap(const ShoreMap&) = delete;
    ShoreMap& operator=(const ShoreMap&) = delete;

    /**
     * @brief Keeps the map around the camera. Waits for it only the first time.
     * @param cameraXZ World X and Z of the camera.
     * @param height Height of the land. Only used during the call.
     * @param seaLevel Height of the sea without waves.
     * @param swell Way that the ocean's swell runs, as X and Z of length 1.
     * @param landVersion Any number that changes when more land has been loaded.
     */
    void follow(const glm::vec2& cameraXZ, const HeightQuery& height, float seaLevel, const glm::vec2& swell, int landVersion);

    /** @brief The shore as the shaders see it. */
    Shore at(const glm::vec2& xz) const;

    /** @brief Gives the current program the map. */
    void bind(int unit) const;

private:
    static constexpr int   SIZE = 512;  ///< Cells along each side.
    static constexpr float CELL = 4.0f; ///< Metres, the same as the land's own data.

    struct Map
    {
        glm::vec2              corner{ 0.0f }; ///< World X and Z of the middle of the first cell.
        std::vector<glm::vec4> cells;          ///< As in Shore.
    };

    static Map measure(const glm::vec2& corner, std::vector<float> depths, const glm::vec2& swell);
    void       show(Map map);

    Map              m_map;
    std::future<Map> m_next;
    glm::vec2        m_askedCentre{ 0.0f };
    int              m_askedVersion = 0;
    GLuint           m_texture = 0;
};
