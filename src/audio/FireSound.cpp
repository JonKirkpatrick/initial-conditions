#include "audio/FireSound.h"
#include "audio/AudioManager.h"
#include "core/Assets.h"

#include <algorithm>
#include <cmath>

FireSound::FireSound()
{
    const sf::SoundBuffer* buffer = Assets::Instance().findSoundBuffer("FireCrackle");
    if (!buffer) return;
    m_loop = std::make_unique<sf::Sound>(*buffer);
    m_loop->setLooping(true);
    m_loop->setRelativeToListener(true);
    m_loop->setAttenuation(0.0f);
    m_loop->setVolume(0.0f);
}

float FireSound::carried(float metres)
{
    constexpr float HALF = 5.0f, LAST = 45.0f; // Metres
    return (1.0f - glm::smoothstep(0.6f * LAST, LAST, metres)) / (1.0f + std::pow(metres / HALF, 1.5f));
}

void FireSound::update(float dt, const glm::vec3& towards, const glm::vec2& facing, float loudness)
{
    if (!m_loop) return;
    constexpr float FOLLOWS = 4.0f; // Per second
    const float     away    = glm::length(towards);
    m_gain += (loudness * carried(away) - m_gain) * (1.0f - std::exp(-FOLLOWS * dt));
    if (m_gain < 0.001f)
    {
        pause();
        return;
    }

    // As in SeaSounds: the listener always looks along -Z, and close by it comes from everywhere
    const glm::vec2 right(-facing.y, facing.x), flat(towards.x, towards.z);
    const float     spread = 1.0f / (1.0f + 0.5f * away), share = (1.0f - spread) / std::max(away, 0.01f);
    m_loop->setPosition({ glm::dot(flat, right) * share, spread + 0.05f, -glm::dot(flat, facing) * share });

    const AudioBus& bus = AudioManager::Instance().sfx;
    m_loop->setVolume(bus.isMuted() ? 0.0f : std::min(m_gain * bus.getBaseVolume(), 100.0f));
    if (m_loop->getStatus() != sf::Sound::Status::Playing) m_loop->play();
}

void FireSound::pause()
{
    if (m_loop) m_loop->pause();
}
