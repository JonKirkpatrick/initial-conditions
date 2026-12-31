#include "renderer/OrbPass.h"
#include "core/Assets.h"
#include "renderer/ShaderLocations.h"

#include <algorithm>
#include <cmath>
#include <omp.h>

OrbPass::OrbPass()
    : m_OrbCreatureProgram(Assets::Instance().getGLProgram("OrbCreature")),
      m_orbFancyProgram(Assets::Instance().getGLProgram("OrbFancy")),
      m_orbShadowProgram(Assets::Instance().getGLProgram("OrbShadow")),
      m_orbFancyShadowProgram(Assets::Instance().getGLProgram("OrbFancyShadow"))
{
    buildVertexCube();
    m_orbStagingBuffer.reserve(MAX_ORB_CAPACITY);
}

OrbPass::~OrbPass()
{
    glDeleteVertexArrays(1, &m_cubeVAO);
    glDeleteVertexArrays(1, &m_fancyVAO);
    glDeleteBuffers(1, &m_cubeVBO);
    glDeleteBuffers(1, &m_cubeEBO);
}

void OrbPass::buildVertexCube()
{
    static const float cubeVerts[] = {
        -1,-1,-1,  1,-1,-1,  1, 1,-1, -1, 1,-1, // back face
        -1,-1, 1,  1,-1, 1,  1, 1, 1, -1, 1, 1, // front face
    };

    // Every face is counterclockwise from outside, so that back faces can be culled
    static const unsigned int cubeIndices[] = {
        0,2,1,  2,0,3, // back
        4,5,6,  6,7,4, // front
        0,4,7,  7,3,0, // left
        1,6,5,  6,1,2, // right
        3,7,6,  6,2,3, // top
        0,5,4,  5,0,1  // bottom
    };

    glGenVertexArrays(1, &m_cubeVAO);
    glGenBuffers(1, &m_cubeVBO);
    glGenBuffers(1, &m_cubeEBO);

    glBindVertexArray(m_cubeVAO);

    // Vertex positions
    glBindBuffer(GL_ARRAY_BUFFER, m_cubeVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(cubeVerts), cubeVerts, GL_STATIC_DRAW);

    glVertexAttribPointer(
        0,          // location = 0 in your vert shader
        3,          // vec3
        GL_FLOAT,
        GL_FALSE,
        3 * sizeof(float),  // tightly packed
        (void*)0
    );
    glEnableVertexAttribArray(0);

    // Per-instance orb data (locations 1-5)
    m_orbInstances.attachToBoundVertexArray();

    // Index buffer
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_cubeEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(cubeIndices), cubeIndices, GL_STATIC_DRAW);

    // The same cube again, with the orb fancy instances
    glGenVertexArrays(1, &m_fancyVAO);
    glBindVertexArray(m_fancyVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_cubeVBO);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    m_fancyInstances.attachToBoundVertexArray();
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_cubeEBO);

    glBindVertexArray(0);
}

void OrbPass::update(const EntityManager& entities, const CTransform3D& playerTransform, const glm::vec3& sunDirection)
{
    streamOrbInstances(entities, playerTransform, sunDirection, "orb",      m_orbStagingBuffer,   m_orbInstances,   MAX_ORB_CAPACITY,   m_orbCasters);
    streamOrbInstances(entities, playerTransform, sunDirection, "orbFancy", m_fancyStagingBuffer, m_fancyInstances, MAX_FANCY_CAPACITY, m_fancyCasters);
}

void OrbPass::streamOrbInstances(const EntityManager& entities, const CTransform3D& playerTransform, const glm::vec3& sunDirection,
                                 const std::string& tag, std::vector<OrbData>& staging,
                                 OrbInstanceBuffer& instances, std::size_t capacity, CasterCounts& casters)
{
    static constexpr float  RADIUS           = 3072.0f;
    static constexpr float  OFFSET_DIST      = 2048.0f;
    static constexpr float  MAX_DIST_SQUARED = RADIUS * RADIUS;

    const sf::Vector3f playerPos = playerTransform.pos;
    const sf::Vector3f playerFwd = playerTransform.forward();
    const sf::Vector3f sphereCenter = playerPos + (playerFwd * OFFSET_DIST);

    staging.clear();

    const auto& orbEntities = entities.getEntities(tag);
    const int numOrbs = static_cast<int>(orbEntities.size());

    // How far away an orb can be and still shade each cascade. A low sun makes long shadows
    constexpr float HIGHEST = 15.0f;  // Metres above the ground its shadow falls on
    constexpr float LONGEST = 150.0f; // Metres. Shadows longer than this may be cut short
    constexpr float MARGIN  = 10.0f;  // Metres, for the size of the orb
    const float sunHeight = std::max(sunDirection.y, 0.01f);
    const float shadowLength = std::min(HIGHEST * std::sqrt(1.0f - sunHeight * sunHeight) / sunHeight, LONGEST);
    std::array<float, ShadowMaps::FAR_CASCADE> reachSquared;
    for (int i = 0; i < ShadowMaps::FAR_CASCADE; ++i)
    {
        const float reach = ShadowMaps::CASCADE_ENDS[i] + shadowLength + MARGIN;
        reachSquared[i] = reach * reach;
    }

    // Per-thread local buffers to avoid contention on the shared vector, one for each cascade
    std::vector<std::array<std::vector<OrbData>, ShadowMaps::NUM_CASCADES>> threadLocalBuffers;

    #pragma omp parallel
    {
        #pragma omp single
        {
            threadLocalBuffers.resize(omp_get_num_threads());
        }

        auto& localBuf = threadLocalBuffers[omp_get_thread_num()];

        #pragma omp for schedule(static)
        for (int i = 0; i < numOrbs; ++i)
        {
            const auto& orb = orbEntities[i];
            if (entities.getOrb(orb).isFigure) continue;
            const auto& t = entities.getTransform(orb);

            const float distSquared = (t.pos - sphereCenter).lengthSquared();
            if (distSquared > MAX_DIST_SQUARED) continue;

            const auto& c    = entities.getOrb(orb);
            const auto& eyes = entities.getEyes(orb);
            const auto& f = t.forward();
            const auto& r = t.right();
            const auto& u = t.up();

            const float dx = t.pos.x - playerPos.x, dz = t.pos.z - playerPos.z;
            const auto  nearest = std::upper_bound(reachSquared.begin(), reachSquared.end(), dx * dx + dz * dz);

            localBuf[nearest - reachSquared.begin()].push_back(OrbData{
                .centreAndSpeciesIdx = { t.pos.x, t.pos.y, t.pos.z, static_cast<float>(c.speciesIdx) },
                .forwardAndRadius    = { f.x, f.y, f.z, c.radius },
                .rightPadded         = { r.x, r.y, r.z, eyes.lowerLid },
                .upPadded            = { u.x, u.y, u.z, eyes.lidSlant },
                .gazeDirDilationAndEyelidClosure = { eyes.gazeDirection.x, eyes.gazeDirection.y, eyes.pupilDilation, eyes.eyelidClosure }
            });
        }
    }

    // Merge thread-local results into the shared staging buffer, respecting the cap
    for (int cascade = 0; cascade < ShadowMaps::NUM_CASCADES; ++cascade)
    {
        for (const auto& buffers : threadLocalBuffers)
        {
            const auto& buf = buffers[cascade];
            const std::size_t toCopy = std::min(capacity - staging.size(), buf.size());
            staging.insert(staging.end(), buf.begin(), buf.begin() + toCopy);
        }
        casters[cascade] = static_cast<int>(staging.size());
    }

    instances.update(staging.data(), staging.size());
}

void OrbPass::renderCreatures()
{
    // ==================== PROGRAM ====================
    Uniforms::useProgram(m_OrbCreatureProgram);

    // ==================== TEXTURES ====================
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, Assets::Instance().getSpeciesDiffuseArray());
    glUniform1i(Uniforms::OrbCreature::DiffuseTex, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, Assets::Instance().getSpeciesNormalArray());
    glUniform1i(Uniforms::OrbCreature::NormalTex, 1);

    // ==================== DRAW ====================
    Assets::Instance().getSpeciesUBO().bind();
    glBindVertexArray(m_cubeVAO);
    glDrawElementsInstanced(GL_TRIANGLES, 36, GL_UNSIGNED_INT, 0, m_orbInstances.count());

    // ==================== CLEANUP ====================
    glBindVertexArray(0);
    Uniforms::useProgram(0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
}

void OrbPass::renderFancies(const std::optional<glm::vec3>& hiddenAt)
{
    Uniforms::useProgram(m_orbFancyProgram);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, Assets::Instance().getOrbFancyTextures());
    glUniform1i(Uniforms::OrbFancy::Textures, 0);

    int hidden = -1;
    if (hiddenAt)
    {
        const auto at = std::ranges::find_if(m_fancyStagingBuffer, [&](const OrbData& orb)
        {
            return glm::vec3(orb.centreAndSpeciesIdx) == *hiddenAt;
        });
        if (at != m_fancyStagingBuffer.end())
            hidden = static_cast<int>(at - m_fancyStagingBuffer.begin());
    }
    glUniform1i(Uniforms::OrbFancy::Hidden, hidden);

    Assets::Instance().getSpeciesUBO().bind();
    Assets::Instance().getOrbFancyUBO().bind();
    glBindVertexArray(m_fancyVAO);
    glDrawElementsInstanced(GL_TRIANGLES, 36, GL_UNSIGNED_INT, 0, m_fancyInstances.count());

    glBindVertexArray(0);
    Uniforms::useProgram(0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
}

void OrbPass::drawShadows(int cascade, const glm::mat4& lightViewProj)
{
    Uniforms::useProgram(m_orbShadowProgram);
    glEnable(GL_CULL_FACE); // Its shader starts from where light enters the box

    glUniformMatrix4fv(Uniforms::ShadowPass::LightViewProj,
                    1, GL_FALSE, &lightViewProj[0][0]);
    glBindVertexArray(m_cubeVAO);
    glDrawElementsInstanced(GL_TRIANGLES, 36, GL_UNSIGNED_INT, 0, m_orbCasters[cascade]);

    // --- ORB FANCY SHADOWS ---
    Uniforms::useProgram(m_orbFancyShadowProgram);
    glDisable(GL_CULL_FACE); // Its shader works from any face of the box
    Assets::Instance().getOrbFancyUBO().bind();
    glUniformMatrix4fv(Uniforms::ShadowPass::LightViewProj,
                    1, GL_FALSE, &lightViewProj[0][0]);
    glBindVertexArray(m_fancyVAO);
    glDrawElementsInstanced(GL_TRIANGLES, 36, GL_UNSIGNED_INT, 0, m_fancyCasters[cascade]);
    glBindVertexArray(0);
}
