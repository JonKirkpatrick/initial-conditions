#include "audio/SeaSounds.h"
#include "audio/AudioManager.h"
#include "core/Assets.h"
#include "renderer/WaterSurface.h"

#include <algorithm>
#include <cmath>

SeaSounds::SeaSounds()
{
    const auto loop = [](const char* name)
    {
        Loop made;
        const sf::SoundBuffer* buffer = Assets::Instance().findSoundBuffer(name);
        if (!buffer) return made;
        made.sound = std::make_unique<sf::Sound>(*buffer);
        made.sound->setLooping(true);
        made.sound->setRelativeToListener(true);
        made.sound->setAttenuation(0.0f);
        made.sound->setVolume(0.0f);
        return made;
    };
    m_wash    = loop("SeaWash");
    m_lapping = loop("SeaLapping");
    m_under   = loop("SeaUnder");
}

float SeaSounds::busVolume() const
{
    const AudioBus& bus = AudioManager::Instance().sfx;
    return bus.isMuted() ? 0.0f : bus.getBaseVolume() * volume;
}

const sf::SoundBuffer* SeaSounds::pick(std::initializer_list<const char*> names)
{
    const int which = std::uniform_int_distribution<int>(0, static_cast<int>(names.size()) - 1)(m_rng);
    return Assets::Instance().findSoundBuffer(names.begin()[which]);
}

// The listener stays where SFML puts it, looking along -Z, since footsteps count on that. So
// sounds move around the listener instead. Only their direction matters: the rest is in the volume.
// Those with a wide spread come from everywhere, which straight above does
sf::Vector3f SeaSounds::inFrontOf(const glm::vec2& towards, float spread) const
{
    const glm::vec2 ahead = m_listener.facing, right(-ahead.y, ahead.x);
    const float     share = 1.0f - spread;
    return { glm::dot(towards, right) * share, spread + 0.05f, -glm::dot(towards, ahead) * share };
}

float SeaSounds::heard(const Voice& voice) const
{
    const float away = voice.isPlayers ? 0.0f : static_cast<float>(glm::distance(voice.place, m_listener.ears));
    const float gets = m_listener.isUnder ? (voice.isPlayers ? 0.6f : 0.35f) : 1.0f; // Little gets through the surface
    return voice.loudness * gets / (1.0f + std::pow(away / voice.carries, 1.5f));
}

void SeaSounds::settle(Voice& voice)
{
    const glm::dvec3 way  = voice.place - m_listener.ears;
    const glm::vec2  flat(way.x, way.z);
    const float      away = glm::length(flat);
    if (voice.isPlayers)
        voice.sound->setPosition({ voice.side, 1.0f, 0.0f });
    else
        voice.sound->setPosition(inFrontOf(away > 0.01f ? flat / away : m_listener.facing, 1.0f / (1.0f + away * 0.5f)));
    voice.sound->setVolume(std::min(heard(voice) * busVolume(), 100.0f));
}

void SeaSounds::settle(Loop& loop, float wanted, const glm::vec2& towards, float spread, float dt)
{
    if (!loop.sound) return;
    loop.gain += (wanted - loop.gain) * (1.0f - std::exp(-loop.follows * dt));
    if (loop.gain < 0.001f)
    {
        loop.sound->pause();
        return;
    }
    loop.sound->setPosition(inFrontOf(towards, spread));
    loop.sound->setVolume(std::min(loop.gain * busVolume(), 100.0f));
    if (loop.sound->getStatus() != sf::Sound::Status::Playing) loop.sound->play();
}

void SeaSounds::play(const sf::SoundBuffer* buffer, const Voice& voice, float pitch)
{
    constexpr float FAINTEST = 0.012f;
    if (!buffer || m_isPaused || heard(voice) < FAINTEST) return;

    auto free = std::find_if(m_voices.begin(), m_voices.end(), [](const Voice& used)
    {
        return used.sound->getStatus() == sf::Sound::Status::Stopped;
    });
    if (free == m_voices.end() && m_voices.size() < VOICES) free = m_voices.emplace(m_voices.end());
    if (free == m_voices.end())
    {
        // Rather lose the faintest one than this, unless this is fainter
        free = std::min_element(m_voices.begin(), m_voices.end(), [this](const Voice& a, const Voice& b) { return heard(a) < heard(b); });
        if (heard(*free) >= heard(voice)) return;
    }

    std::unique_ptr<sf::Sound> sound = std::move(free->sound);
    if (sound) { sound->stop(); sound->setBuffer(*buffer); }
    else         sound = std::make_unique<sf::Sound>(*buffer);
    free->place     = voice.place;
    free->loudness  = voice.loudness;
    free->carries   = voice.carries;
    free->isPlayers = voice.isPlayers;
    free->side      = voice.side;
    free->sound     = std::move(sound);
    free->sound->setRelativeToListener(true);
    free->sound->setAttenuation(0.0f);
    free->sound->setPitch((m_listener.isUnder ? 0.6f : 1.0f) * pitch * std::uniform_real_distribution<float>(0.92f, 1.08f)(m_rng));
    settle(*free);
    free->sound->play();
}

void SeaSounds::update(float dt, const Listener& listener, const WaterSurface& sea, const DepthQuery& depthAt, float windSpeed)
{
    m_listener = listener;
    if (m_isPaused)
    {
        m_isPaused = false;
        for (Voice& voice : m_voices)
            if (voice.sound->getStatus() == sf::Sound::Status::Paused) voice.sound->play();
    }

    // 1. The shore as a whole
    const glm::vec2       here(listener.ears.x, listener.ears.z);
    const ShoreMap::Shore shore  = sea.shoreAt(here);
    const float           slope  = glm::length(shore.away);
    const glm::vec2       out    = slope > 0.05f ? shore.away / slope : glm::vec2(0.0f);
    const float           strong = glm::clamp(windSpeed / 10.0f, 0.0f, 1.0f);
    const float           along  = std::abs(shore.distance);
    const float           away   = std::hypot(along, listener.aboveSea);

    const float wash = (0.25f + 0.45f * strong) * glm::mix(0.6f, 1.0f, shore.exposure) / (1.0f + std::pow(away / 35.0f, 1.5f))
                     * (1.0f - glm::smoothstep(0.7f * ShoreMap::FURTHEST, 0.95f * ShoreMap::FURTHEST, along));
    // Going under cuts the air off at once
    const float open = listener.isUnder ? 0.15f : 1.0f;
    m_wash.follows   = m_lapping.follows = m_under.follows = listener.isUnder != m_wasUnder ? 60.0f : std::max(m_wash.follows - 40.0f * dt, 1.5f);
    m_wasUnder       = listener.isUnder;
    settle(m_under, listener.isUnder ? 0.7f : 0.0f, glm::vec2(0.0f), 1.0f, dt);
    settle(m_wash, wash * open, shore.distance > 0.0f ? -out : out, std::max(0.35f, 1.0f / (1.0f + away * 0.1f)), dt);

    // 2. The water around the player
    const float close = (1.0f - glm::smoothstep(0.8f, 3.5f, listener.aboveSea)) * glm::smoothstep(-6.0f, 1.0f, shore.distance);
    settle(m_lapping, (listener.isUnder ? 0.0f : 1.0f) * close * (0.35f + 0.35f * strong), glm::vec2(0.0f), 1.0f, dt);

    // 3. Waves that break
    constexpr float APART = 22.0f; // Metres along the shore
    const glm::vec2 sideways(-out.y, out.x);
    for (int i = 0; i < SPOTS; ++i)
    {
        Spot& spot = m_spots[i];
        spot.quiet = std::max(spot.quiet - dt, 0.0f);
        if (slope <= 0.05f) continue;

        glm::vec2 place = here + sideways * (APART * (i - SPOTS / 2));
        ShoreMap::Shore there{};
        for (int step = 0; step < 4; ++step)
        {
            there = sea.shoreAt(place);
            const float size = glm::length(there.away);
            if (size < 0.05f) break;
            place += there.away / size * (spot.breaksAt - there.distance);
        }
        there = sea.shoreAt(place);
        if (std::abs(there.distance - spot.breaksAt) > 3.0f) continue;

        const WaterSurface::Breaker breaker = sea.breakerAt(place, depthAt(place));
        const bool crestCame = spot.sinceCrest > 0.7f && breaker.sinceCrest < 0.3f;
        spot.sinceCrest = breaker.sinceCrest;
        if (!crestCame || spot.quiet > 0.0f) continue;

        spot.quiet = 3.0f;
        const float strength = std::min(breaker.breaking * (0.15f + breaker.height), 1.0f);
        Voice voice;
        voice.place    = { place.x, listener.ears.y - listener.aboveSea, place.y };
        voice.loudness = 1.1f * strength;
        voice.carries  = 22.0f;
        play(pick({ "SeaBreaker1", "SeaBreaker2", "SeaBreaker3" }), voice, glm::mix(1.2f, 0.85f, strength)); // Big ones rumble

        // The higher the waves, the further out the next one tips over
        const glm::vec2 seawards = glm::normalize(there.away);
        for (const float distance : { 14.0f, 10.0f, 7.0f, 5.0f, 3.5f, 2.0f })
        {
            spot.breaksAt = distance;
            const glm::vec2 further = place + seawards * (distance - there.distance);
            if (sea.breakerAt(further, depthAt(further)).breaking > 0.6f) break;
        }
    }

    for (Voice& voice : m_voices)
        if (voice.sound->getStatus() == sf::Sound::Status::Playing) settle(voice);
}

void SeaSounds::splash(const glm::dvec3& place, float size, float speed)
{
    const float strength = size * speed;
    Voice voice;
    voice.place    = place;
    voice.loudness = glm::clamp(0.12f + 0.22f * strength, 0.0f, 1.0f);
    voice.carries  = 6.0f + 4.0f * std::min(size, 2.0f);
    const bool isBig = strength > 1.2f;
    play(isBig ? pick({ "SeaSplash1", "SeaSplash2" }) : pick({ "SeaPlop1", "SeaPlop2" }), voice,
         glm::clamp(1.35f - 0.4f * size, 0.7f, 1.4f)); // Small things sound higher
}

void SeaSounds::stroke(bool isLeft, bool isFast)
{
    Voice voice;
    voice.isPlayers = true;
    voice.side      = isLeft ? -0.4f : 0.4f;
    voice.loudness  = isFast ? 0.65f : 0.45f;
    play(pick({ "SeaStroke1", "SeaStroke2" }), voice, isFast ? 1.15f : 0.95f);
}

void SeaSounds::wade(bool isLeft, float depth, float speed)
{
    Voice voice;
    voice.isPlayers = true;
    voice.side      = isLeft ? -0.2f : 0.2f;
    voice.loudness  = glm::smoothstep(0.0f, 0.3f, depth) * glm::clamp(0.2f + 0.08f * speed, 0.2f, 0.7f);
    play(pick({ "SeaWade1", "SeaWade2" }), voice, glm::mix(1.2f, 0.85f, glm::clamp(depth, 0.0f, 1.0f)));
}

void SeaSounds::pause()
{
    m_isPaused = true;
    for (Loop* loop : { &m_wash, &m_lapping, &m_under })
        if (loop->sound) loop->sound->pause();
    for (Voice& voice : m_voices)
        if (voice.sound->getStatus() == sf::Sound::Status::Playing) voice.sound->pause();
}
