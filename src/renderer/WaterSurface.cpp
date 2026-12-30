#include "renderer/WaterSurface.h"
#include "core/Assets.h"
#include "renderer/ShaderLocations.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <random>
#include <vector>

namespace {

constexpr double GRAVITY = 9.81;
constexpr double CIRCLE  = 6.283185307179586;

const glm::dvec2 SWELL(-0.94, 0.34); // Comes in from the open Atlantic, whatever the wind does here

// Must match common/water.glsl
constexpr float SHORE_OMEGA = 0.9666f;
constexpr float SHORE_SLOPE = 0.13f;
constexpr float SHORE_SHELF = 34.6f;
constexpr float FULL_WAVES  = 4.3f;

float shoreShare(float away) { return 1.0f - glm::smoothstep(45.0f, 140.0f, away); }

float openShare(float away, float waveLength)
{
    return 1.0f - 0.85f * shoreShare(away) * glm::smoothstep(8.0f, 20.0f, waveLength);
}

/// Always gives the same numbers, so that every machine has the same sea.
double randomShare(int i, int seed)
{
    const double x = std::sin(i * 127.1 + seed * 311.7) * 43758.5453;
    return x - std::floor(x);
}

glm::dvec2 turned(const glm::dvec2& v, double angle)
{
    const double s = std::sin(angle), c = std::cos(angle);
    return { v.x * c - v.y * s, v.x * s + v.y * c };
}

/// Round cells packed together: distance to the edge between them, 0 on it. Repeats after `cells`.
float cellEdge(float x, float y, int cells, int seed)
{
    x *= cells;
    y *= cells;
    const int cx = static_cast<int>(std::floor(x)), cy = static_cast<int>(std::floor(y));
    float nearest = 9.0f, second = 9.0f;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
        {
            const int   id = ((cy + dy + cells) % cells) * cells + (cx + dx + cells) % cells;
            const float px = cx + dx + static_cast<float>(randomShare(id, seed));
            const float py = cy + dy + static_cast<float>(randomShare(id, seed + 1));
            const float d  = std::hypot(px - x, py - y);
            if (d < nearest) { second = nearest; nearest = d; }
            else second = std::min(second, d);
        }
    return second - nearest;
}

} // namespace

WaterSurface::WaterSurface()
    : m_skyMapProgram(Assets::Instance().getGLProgram("SkyMap"))
{
    for (int i = 0; i < WAVES; ++i) m_waves[i].phase = CIRCLE * randomShare(i, 9);
    makeRipples();
    makeSkyMap();
}

WaterSurface::~WaterSurface()
{
    const GLuint textures[] = { m_ripples, m_skyMap };
    glDeleteTextures(2, textures);
    glDeleteFramebuffers(1, &m_skyMapFBO);
}

void WaterSurface::makeRipples()
{
    constexpr int   COUNT  = 72;
    constexpr float CIRCLE = 6.2831853f;

    // Each wave fits the tile a whole number of times. They run roughly along x, within about 60
    // degrees. The generator's raw numbers are the same on every machine
    struct Ripple { int x, y; float slopeX, slopeY, phase; };
    std::mt19937 random(11);
    const auto share = [&random] { return static_cast<float>(random() >> 8) / 16777216.0f; };

    std::vector<Ripple> ripples;
    while (ripples.size() < COUNT)
    {
        const float count   = 3.0f * std::pow(12.0f, share()); // 3 to 36 to a tile
        const float heading = (share() + share() - 1.0f) * 1.1f;
        const int   x       = static_cast<int>(std::lround(count * std::cos(heading)));
        const int   y       = static_cast<int>(std::lround(count * std::sin(heading)));
        const float length  = std::hypot(static_cast<float>(x), static_cast<float>(y));

        // Together their slopes have a mean square of 1
        const float slope = std::sqrt(2.0f / COUNT);
        ripples.push_back({ x, y, slope * x / length, slope * y / length, CIRCLE * share() });
    }

    std::vector<float> pixels(RIPPLES_SIZE * RIPPLES_SIZE * 4);
    #pragma omp parallel for schedule(static)
    for (int y = 0; y < RIPPLES_SIZE; ++y)
        for (int x = 0; x < RIPPLES_SIZE; ++x)
        {
            float slopeX = 0.0f, slopeY = 0.0f;
            for (const Ripple& r : ripples)
            {
                const int   turns = (r.x * x + r.y * y) % RIPPLES_SIZE;
                const float wave  = std::cos(CIRCLE * turns / RIPPLES_SIZE + r.phase);
                slopeX += r.slopeX * wave;
                slopeY += r.slopeY * wave;
            }
            float* pixel = &pixels[(y * RIPPLES_SIZE + x) * 4];
            pixel[0] = slopeX;
            pixel[1] = slopeY;
            pixel[2] = slopeX * slopeX + slopeY * slopeY;

            // Foam is a lace of bubbles, thickest along the edges between them
            const float u = (x + 0.5f) / RIPPLES_SIZE, v = (y + 0.5f) / RIPPLES_SIZE;
            const float lace = 0.6f * cellEdge(u, v, 9, 3) + 0.4f * cellEdge(u, v, 23, 5);
            pixel[3] = std::clamp(1.0f - 1.6f * lace, 0.0f, 1.0f);
        }

    glGenTextures(1, &m_ripples);
    glBindTexture(GL_TEXTURE_2D, m_ripples);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, RIPPLES_SIZE, RIPPLES_SIZE, 0, GL_RGBA, GL_FLOAT, pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

    // Water is mostly seen at a slant, which blurs too much without this
    if (GLEW_EXT_texture_filter_anisotropic)
    {
        GLfloat most = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &most);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(most, 4.0f));
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

void WaterSurface::makeSkyMap()
{
    glGenTextures(1, &m_skyMap);
    glBindTexture(GL_TEXTURE_2D, m_skyMap);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, SKY_MAP_SIZE, SKY_MAP_SIZE, 0, GL_RGBA, GL_FLOAT, nullptr);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenFramebuffers(1, &m_skyMapFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_skyMapFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_skyMap, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cerr << "Sky map framebuffer is incomplete" << std::endl;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void WaterSurface::update(float dt, const glm::vec2& windDirection, float windSpeed, const glm::vec2& cameraXZ)
{
    // 1. The wind that the sea feels follows the real one after a few seconds
    constexpr float CALM = 0.05f; // Keeps its direction meaningful without wind
    const float     length = glm::length(windDirection);
    const glm::vec2 wind   = (length > 0.001f ? windDirection / length : glm::vec2(1.0f, 0.0f)) * std::max(windSpeed, CALM);
    m_wind    = m_started ? glm::mix(wind, m_wind, std::exp(-dt / 4.0f)) : wind;
    const bool isFirst = !m_started;
    m_started = true;

    const double     speed   = std::max(glm::length(m_wind), 0.01f);
    const glm::dvec2 heading = glm::dvec2(m_wind) / speed;

    // 2. Count from the camera from now on
    const glm::dvec2 moved = glm::dvec2(cameraXZ) - glm::dvec2(m_origin);
    m_origin = cameraXZ;
    for (Wave& wave : m_waves) wave.phase += glm::dot(wave.vector, moved);
    for (Layer& layer : m_layers)
        layer.offset += glm::dvec2(glm::dot(moved, layer.across), glm::dot(moved, glm::dvec2(-layer.across.y, layer.across.x)));

    // 3. Swell, and what it turns into along the shore
    const auto setWave = [&](Wave& wave, const glm::dvec2& direction, double waveLength, double height) {
        const double k = CIRCLE / waveLength;
        wave.vector = direction * k;
        wave.height = height;
        wave.phase  = std::fmod(wave.phase - std::sqrt(GRAVITY * k) * dt, CIRCLE); // Long waves are faster
    };
    setWave(m_waves[0], SWELL, 67.0, 0.24);
    setWave(m_waves[1], turned(SWELL, 0.35), 43.0, 0.13);
    m_shorePhase  = std::fmod(m_shorePhase + SHORE_OMEGA * dt, CIRCLE);
    m_setPhase    = std::fmod(m_setPhase + 0.11 * dt, CIRCLE);
    m_shoreHeight = static_cast<float>(0.18 + 0.045 * std::min(speed, 12.0));

    // 4. Waves that the wind has raised here, each standing for a band of the Pierson-Moskowitz
    // spectrum of a sea that has settled down to this wind
    constexpr double LONGEST = 95.0, SHORTEST = 1.9;
    constexpr int    BANDS   = WAVES - SWELLS;
    const double     ratio   = std::pow(SHORTEST / LONGEST, 1.0 / BANDS);
    const double     peak    = 0.855 * GRAVITY / speed;
    double           slopes  = 0.0; // Mean square, of all of them

    // A wave that turned would sweep sideways far from the camera. So when the wind has turned, a
    // few at a time fade out instead, and come back with its new direction
    constexpr double STRAYED = 0.12, FADES = 3.0; // Radians, seconds
    constexpr int    AT_ONCE = 5;
    int fading = static_cast<int>(std::count_if(m_waves.begin(), m_waves.end(), [](const Wave& wave) { return wave.isFading || wave.shown < 1.0; }));
    for (int i = 0; i < BANDS; ++i)
    {
        const double longer     = LONGEST * std::pow(ratio, i);
        const double waveLength = longer * std::pow(ratio, 0.25 + 0.5 * randomShare(i, 1));
        const double low        = std::sqrt(GRAVITY * CIRCLE / longer);
        const double high       = std::sqrt(GRAVITY * CIRCLE / (longer * ratio));
        const double omega      = std::sqrt(GRAVITY * CIRCLE / waveLength);
        const double energy     = 0.0081 * GRAVITY * GRAVITY / std::pow(omega, 5.0) * std::exp(-1.25 * std::pow(peak / omega, 4.0));
        const double height     = std::sqrt(2.0 * energy * (high - low));

        // Short waves stray further from the wind than long ones
        const double stray = (2.0 * randomShare(i, 2) - 1.0) * (0.35 + 0.65 * i / BANDS);
        const glm::dvec2 wanted = turned(heading, stray);
        Wave&            wave   = m_waves[SWELLS + i];
        if (isFirst)
        {
            wave.heading  = wanted;
            wave.shown    = 1.0;
            wave.isFading = false;
        }
        else if (!wave.isFading && wave.shown >= 1.0 && fading < AT_ONCE && glm::dot(wave.heading, wanted) < std::cos(STRAYED))
        {
            wave.isFading = true;
            ++fading;
        }
        wave.shown = std::clamp(wave.shown + (wave.isFading ? -dt : dt) / FADES, 0.0, 1.0);
        if (wave.isFading && wave.shown <= 0.0)
        {
            wave.heading  = wanted;
            wave.isFading = false;
        }
        const double seen = height * glm::smoothstep(0.0, 1.0, wave.shown);
        setWave(wave, wave.heading, waveLength, seen);
        slopes += 0.5 * std::pow(seen * CIRCLE / waveLength, 2.0);
    }

    // 5. Ripples make up for the rest of the slopes. Measured at sea, their mean square grows evenly
    // with the wind
    m_rippleStrength = static_cast<float>(std::sqrt(std::max(0.0005 + 0.005 * speed - slopes, 0.0004) / LAYERS));
    m_whitecaps      = glm::smoothstep(3.5f, 9.0f, static_cast<float>(speed));

    constexpr double TILES[LAYERS]  = { 31.0, 11.3, 3.7 };
    constexpr double ANGLES[LAYERS] = { 0.25, -0.45, 0.10 };
    for (int i = 0; i < LAYERS; ++i)
    {
        const double pace = std::sqrt(GRAVITY * TILES[i] / 8.0 / CIRCLE); // Most of their waves are 1/8 of a tile
        // Ripples are only seen close by, where turning them slowly does not show
        constexpr double TURNS = 0.005; // Radians per second
        Layer&       layer = m_layers[i];
        const double off   = std::remainder(std::atan2(heading.y, heading.x) + ANGLES[i] - layer.angle, CIRCLE);
        layer.angle  += isFirst ? off : std::clamp(off, -TURNS * dt, TURNS * dt);
        layer.across  = glm::dvec2(std::cos(layer.angle), std::sin(layer.angle)) / TILES[i];
        m_layers[i].offset.x -= pace * dt / TILES[i];
        m_layers[i].offset   -= glm::floor(m_layers[i].offset);
    }
}

void WaterSurface::followShore(const glm::vec2& cameraXZ, const ShoreMap::HeightQuery& height, float seaLevel, int landVersion)
{
    m_shore.follow(cameraXZ, height, seaLevel, glm::vec2(SWELL), landVersion);
}

WaterSurface::ShoreWave WaterSurface::shoreWave(const ShoreMap::Shore& shore, const glm::vec2& xz, float depth) const
{
    // Step by step the same as in common/water.glsl, where it is explained
    const float lone = std::min(glm::dot(shore.away, shore.away), 1.0f);
    float       size = m_shoreHeight * shoreShare(shore.distance) * shore.exposure * lone;
    if (size < 0.002f) return {};

    const float gravity  = static_cast<float>(GRAVITY);
    const float away     = std::max(shore.distance, 0.0f) + 1.0f;
    const float felt     = std::min(away, SHORE_SHELF);
    const float steepest = SHORE_OMEGA / std::sqrt(gravity * SHORE_SLOPE * felt);
    const float bends    = 1.1f * std::sin(0.011f * xz.x + 0.3f) + 0.9f * std::sin(0.017f * xz.y + 1.0f) + 0.5f * std::sin(0.041f * (xz.x + xz.y));
    const float phase    = static_cast<float>(m_shorePhase) + 2.0f * SHORE_OMEGA * std::sqrt(felt / (gravity * SHORE_SLOPE))
                         + (away - felt) * steepest + bends;
    size *= 0.75f + 0.25f * std::sin(0.021f * xz.x - 0.014f * xz.y + static_cast<float>(m_setPhase));

    const float grown  = size * std::pow(SHORE_SHELF / felt, 0.25f);
    const float near   = 1.0f - glm::smoothstep(8.0f, 45.0f, shore.distance);
    const float most   = 0.28f * std::max(depth, 0.0f) + 0.03f;
    const float tall   = 2.0f * std::min(grown, most);
    const float lean   = 0.6f * near;
    const float power  = 1.0f + 1.5f * near;
    const float angle  = phase + lean * std::sin(phase);
    const float rise   = std::max(0.5f + 0.5f * std::sin(angle), 0.0001f);
    const float crest  = std::pow(rise, power);
    const float change = power * crest / rise * 0.5f * std::cos(angle) * (1.0f + lean * std::cos(phase));

    ShoreWave wave;
    wave.breaker  = { tall, glm::smoothstep(0.8f, 1.3f, grown / most) * glm::smoothstep(-0.2f, 0.3f, depth),
                      static_cast<float>(glm::fract((angle - CIRCLE / 4.0) / CIRCLE)) };
    wave.height   = tall * (crest - glm::mix(0.5f, 0.34f, near));
    wave.rising   = tall * change * SHORE_OMEGA;
    wave.slope    = shore.away * (tall * change * steepest);
    // Water moves with a crest and against a trough, faster where it is shallow
    wave.velocity = shore.away * (-wave.height * std::sqrt(gravity / std::max(depth + wave.height, 0.5f)));
    return wave;
}

WaterSurface::Breaker WaterSurface::breakerAt(const glm::vec2& xz, float depth) const
{
    return shoreWave(m_shore.at(xz), xz, depth).breaker;
}

WaterSurface::Point WaterSurface::surfaceAt(const glm::vec2& xz, float depth, float seaLevel) const
{
    // Must match shoreShelter in common/water.glsl and the choice of waves in ocean.vert
    const float shelter = glm::mix(0.3f, 1.0f, glm::smoothstep(0.0f, FULL_WAVES, depth));
    const float quad    = std::max(0.5f, glm::distance(xz, m_origin) / 30.5f);

    const ShoreMap::Shore shore = m_shore.at(xz);
    struct Seen { glm::vec2 direction; float k, height, phase, pace; };
    std::array<Seen, WAVES> seen;
    int count = 0;
    const glm::dvec2 place = glm::dvec2(xz) - glm::dvec2(m_origin);
    for (const Wave& wave : m_waves)
    {
        const float k      = static_cast<float>(glm::length(wave.vector));
        const float height = static_cast<float>(wave.height) * shelter
                           * openShare(shore.distance, static_cast<float>(CIRCLE) / k)
                           * glm::smoothstep(2.5f, 5.0f, static_cast<float>(CIRCLE) / k / quad);
        if (height < 0.0005f) continue;
        seen[count++] = { glm::vec2(wave.vector) / k, k, height,
                          static_cast<float>(std::remainder(glm::dot(wave.vector, place) + wave.phase, CIRCLE)),
                          std::sqrt(static_cast<float>(GRAVITY) * k) };
    }

    // Waves also move water sideways. Find the bit of water that is at this place now
    glm::vec2 rest(0.0f);
    for (int round = 0; round < 3; ++round)
    {
        glm::vec2 moved(0.0f);
        for (int i = 0; i < count; ++i)
            moved += seen[i].direction * (seen[i].height * std::cos(seen[i].phase + seen[i].k * glm::dot(seen[i].direction, rest)));
        rest = -moved;
    }

    glm::vec2 slope(0.0f), sideways(0.0f);
    float height = 0.0f, rising = 0.0f, squeeze = 0.0f;
    for (int i = 0; i < count; ++i)
    {
        const Seen& wave  = seen[i];
        const float phase = wave.phase + wave.k * glm::dot(wave.direction, rest);
        const float s = std::sin(phase) * wave.height, c = std::cos(phase) * wave.height;
        height   += s;
        slope    += wave.direction * (wave.k * c);
        squeeze  += wave.k * s;
        rising   -= wave.pace * c;
        sideways += wave.direction * (wave.pace * s);
    }
    slope /= std::max(1.0f - squeeze, 0.3f);

    // Those towards the shore only move it up and down
    const ShoreWave towardsShore = shoreWave(m_shore.at(xz + rest), xz + rest, depth);
    height   += towardsShore.height;
    slope    += towardsShore.slope;
    rising   += towardsShore.rising;
    sideways += towardsShore.velocity;

    // The wind drags the top of the sea along
    constexpr float DRAGGED = 0.04f;
    sideways += m_wind * (DRAGGED * shelter);
    return { height, glm::normalize(glm::vec3(-slope.x, 1.0f, -slope.y)), { sideways.x, rising, sideways.y } };
}

float WaterSurface::highestWave() const
{
    double sum = 2.0 * 2.0 * m_shoreHeight; // Those along the shore grow to at most about twice their size
    for (const Wave& wave : m_waves) sum += wave.height;
    return static_cast<float>(sum);
}

void WaterSurface::beginSkyMap()
{
    glBindFramebuffer(GL_FRAMEBUFFER, m_skyMapFBO);
    glViewport(0, 0, SKY_MAP_SIZE, SKY_MAP_SIZE);
    Uniforms::useProgram(m_skyMapProgram);
}

void WaterSurface::endSkyMap()
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_skyMap);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void WaterSurface::bind(int skyMapUnit, int ripplesUnit, int shoreMapUnit) const
{
    m_shore.bind(shoreMapUnit);
    glUniform3f(Uniforms::Ocean::ShoreWave, static_cast<float>(m_shorePhase), static_cast<float>(m_setPhase), m_shoreHeight);

    glActiveTexture(GL_TEXTURE0 + skyMapUnit);
    glBindTexture(GL_TEXTURE_2D, m_skyMap);
    glUniform1i(Uniforms::Ocean::SkyMap, skyMapUnit);

    glActiveTexture(GL_TEXTURE0 + ripplesUnit);
    glBindTexture(GL_TEXTURE_2D, m_ripples);
    glUniform1i(Uniforms::Ocean::Ripples, ripplesUnit);

    std::array<glm::vec4, WAVES>  waves;
    std::array<glm::vec4, LAYERS> layers;
    std::transform(m_waves.begin(), m_waves.end(), waves.begin(),
                   [](const Wave& wave) { return glm::vec4(glm::dvec4(wave.vector, wave.height, wave.phase)); });
    std::transform(m_layers.begin(), m_layers.end(), layers.begin(),
                   [](const Layer& layer) { return glm::vec4(glm::dvec4(layer.across, layer.offset)); });
    glUniform4fv(Uniforms::Ocean::Waves, WAVES, &waves[0].x);
    glUniform4fv(Uniforms::Ocean::RippleLayers, LAYERS, &layers[0].x);
    glUniform2f(Uniforms::Ocean::WaveOrigin, m_origin.x, m_origin.y);
    glUniform1f(Uniforms::Ocean::RippleStrength, m_rippleStrength);
    glUniform1f(Uniforms::Ocean::Whitecaps, m_whitecaps);
}
