/**
 * @file SeaSounds.h
 * @brief What the sea sounds like from where the player stands.
 */

#pragma once

#include <SFML/Audio.hpp>
#include <array>
#include <functional>
#include <glm/glm.hpp>
#include <memory>
#include <random>
#include <string>
#include <vector>

class WaterSurface;

/**
 * @brief Plays surf along the nearest shore, in time with the waves that are drawn there, and the
 *        splashes of whatever is in the water.
 */
class SeaSounds
{
public:
    using DepthQuery = std::function<float(const glm::vec2& xz)>; ///< Metres of still water at a place.

    struct Listener
    {
        glm::dvec3 ears{ 0.0 };
        glm::vec2  facing{ 0.0f, -1.0f }; ///< Along X and Z.
        float      aboveSea = 0.0f;       ///< Metres from the still sea up to the ears.
        bool       isUnder  = false;      ///< Below the surface.
    };

    SeaSounds();

    SeaSounds(const SeaSounds&) = delete;
    SeaSounds& operator=(const SeaSounds&) = delete;

    /** @brief Follows the listener, and starts the sound of waves that break. Call once per frame. */
    void update(float dt, const Listener& listener, const WaterSurface& sea, const DepthQuery& depthAt, float windSpeed);

    /**
     * @brief Something hits the water.
     * @param size Its radius in metres.
     * @param speed How fast it goes in, in metres per second.
     */
    void splash(const glm::dvec3& place, float size, float speed);

    /** @brief The player pulls an arm through the water. */
    void stroke(bool isLeft, bool isFast);

    /** @brief The player puts a foot down in water this deep. */
    void wade(bool isLeft, float depth, float speed);

    /** @brief Falls silent until the next update. */
    void pause();

    float volume = 1.0f; ///< Of all of them, next to the other effects.

private:
    static constexpr int SPOTS  = 3;  ///< Along the shore, where waves are heard to break.
    static constexpr int VOICES = 14; ///< One-off sounds at the same time.

    struct Loop
    {
        std::unique_ptr<sf::Sound> sound;
        float gain = 0.0f; ///< 0 to 1, follows what it should be.
        float follows = 1.5f; ///< How fast, per second.
    };

    struct Voice
    {
        std::unique_ptr<sf::Sound> sound;
        glm::dvec3 place{ 0.0 };
        float loudness = 0.0f; ///< Close by, 0 to 1.
        float carries  = 1.0f; ///< Metres at which half of it is left.
        bool  isPlayers = false; ///< Moves along with the listener, who made it.
        float side      = 0.0f;  ///< Of the player: -1 left, 1 right.
    };

    struct Spot
    {
        float breaksAt   = 7.0f; ///< Metres from the shore.
        float sinceCrest = 0.0f;
        float quiet      = 0.0f; ///< Seconds before it may sound again.
    };

    const sf::SoundBuffer* pick(std::initializer_list<const char*> names);
    void  play(const sf::SoundBuffer* buffer, const Voice& voice, float pitch);
    float heard(const Voice& voice) const;
    void  settle(Voice& voice);
    void  settle(Loop& loop, float wanted, const glm::vec2& towards, float spread, float dt);
    float busVolume() const;
    sf::Vector3f inFrontOf(const glm::vec2& towards, float spread) const;

    Listener m_listener;
    Loop     m_wash;    ///< All waves on the shore that are too far to tell apart.
    Loop     m_lapping; ///< Against the player, when close to the water.
    Loop     m_under;   ///< The sea as heard from below the surface.
    std::vector<Voice>      m_voices;
    std::array<Spot, SPOTS> m_spots;
    std::mt19937            m_rng{ 17 };
    bool                    m_isPaused = false;
    bool                    m_wasUnder = false;
};
