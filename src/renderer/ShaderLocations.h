#pragma once

#include <GL/glew.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <regex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Uniforms {

namespace detail {

struct ShaderBindingEntry
{
    std::string cppNamespace; ///< Set for uniforms only.
    std::string cppSymbol;    ///< Set for uniforms only.
    std::string glslName;
    GLint       location = -1; ///< Set for vertex inputs and fragment outputs only.
};

inline std::string makeKey(const std::string& cppNamespace, const std::string& cppSymbol)
{
    return cppNamespace + "::" + cppSymbol;
}

/**
 * @brief Maps the C++ uniform symbols and shader in/out variables in shader_locations.json
 *        to OpenGL locations.
 * 
 * GLSL 4.10 cannot assign uniform locations in the shader, so they are queried by name once
 * per program after linking. Vertex inputs and fragment outputs keep explicit locations.
 */
class Registry
{
public:
    static Registry& instance()
    {
        static Registry registry;
        return registry;
    }

    /// Looks up every uniform listed for `targetName` in a freshly linked program.
    void registerProgram(GLuint program, const std::string& targetName)
    {
        ensureLoaded();

        auto& locations = m_uniformsByProgram[program];
        locations.clear();
        for (const auto& entry : entriesFor(targetName))
        {
            if (!entry.cppSymbol.empty())
            {
                // -1 when the uniform is absent or optimised out; glUniform* ignores it.
                locations[makeKey(entry.cppNamespace, entry.cppSymbol)] =
                    glGetUniformLocation(program, entry.glslName.c_str());
            }
        }
    }

    void useProgram(GLuint program)
    {
        glUseProgram(program);
        const auto it = m_uniformsByProgram.find(program);
        m_activeUniforms = (it != m_uniformsByProgram.end()) ? &it->second : nullptr;
    }

    GLint location(const char* cppNamespace, const char* cppSymbol)
    {
        const std::string key = makeKey(cppNamespace, cppSymbol);
        if (m_activeUniforms != nullptr)
        {
            const auto it = m_activeUniforms->find(key);
            if (it != m_activeUniforms->end())
            {
                return it->second;
            }
        }

        if (m_reportedKeys.insert(key).second)
        {
            std::cerr << "Uniform " << key << " is not listed in shader_locations.json "
                      << "for the active program" << std::endl;
        }
        return -1;
    }

    /// Fills in the `layout(location = X)` placeholders on vertex inputs and fragment outputs.
    std::string rewriteShaderLayoutLocations(const std::string& source, const std::string& targetName)
    {
        ensureLoaded();

        std::unordered_map<std::string, GLint> locationByGlslName;
        for (const auto& entry : entriesFor(targetName))
        {
            if (entry.location >= 0)
            {
                locationByGlslName[entry.glslName] = entry.location;
            }
        }

        std::ostringstream rewritten;
        std::istringstream input(source);
        std::string line;

        const std::regex declarationRegex(R"((?:in|out)\s+.*\b([A-Za-z_][A-Za-z0-9_]*)\s*(?:\[[^\]]+\])?\s*;)");
        const std::regex locationRegex(R"(layout\s*\(\s*location\s*=\s*[^)]+\))");

        while (std::getline(input, line))
        {
            std::smatch match;
            if (std::regex_search(line, match, declarationRegex))
            {
                const auto locationIt = locationByGlslName.find(match[1].str());
                if (locationIt != locationByGlslName.end())
                {
                    line = std::regex_replace(line,
                                              locationRegex,
                                              "layout(location = " + std::to_string(locationIt->second) + ")");
                }
            }

            rewritten << line << '\n';
        }

        return rewritten.str();
    }

private:
    using LocationTable = std::unordered_map<std::string, GLint>;

    const std::vector<ShaderBindingEntry>& entriesFor(const std::string& targetName) const
    {
        const auto it = m_entriesByTarget.find(targetName);
        return (it != m_entriesByTarget.end()) ? it->second : m_sharedEntries;
    }

    void ensureLoaded()
    {
        if (m_loaded)
        {
            return;
        }
        m_loaded = true;

        const std::array<std::filesystem::path, 2> candidates = {
            std::filesystem::path("shaders/shader_locations.json"),
            std::filesystem::path("bin/shaders/shader_locations.json")
        };

        for (const auto& candidate : candidates)
        {
            std::ifstream file(candidate);
            if (!file.is_open())
            {
                continue;
            }

            nlohmann::json data;
            try
            {
                file >> data;
            }
            catch (const nlohmann::json::parse_error& e)
            {
                std::cerr << "Shader location registry parse error (" << candidate.string()
                          << "): " << e.what() << std::endl;
                return;
            }

            if (data.contains("shared"))
            {
                appendEntries(m_sharedEntries, data["shared"]);
            }

            if (!data.contains("targets") || !data["targets"].is_object())
            {
                std::cerr << "Shader location registry missing 'targets' object: "
                          << candidate.string() << std::endl;
                return;
            }

            for (const auto& [targetName, entriesJson] : data["targets"].items())
            {
                auto entries = m_sharedEntries;
                appendEntries(entries, entriesJson);
                m_entriesByTarget[targetName] = std::move(entries);
            }
            return;
        }

        std::cerr << "Could not find shader_locations.json" << std::endl;
    }

    static void appendEntries(std::vector<ShaderBindingEntry>& entries, const nlohmann::json& entriesJson)
    {
        if (!entriesJson.is_array())
        {
            return;
        }

        for (const auto& entryJson : entriesJson)
        {
            if (!entryJson.contains("glsl"))
            {
                continue;
            }

            ShaderBindingEntry entry;
            entry.glslName     = entryJson.at("glsl").get<std::string>();
            entry.cppNamespace = entryJson.value("cppNamespace", "");
            entry.cppSymbol    = entryJson.value("cppSymbol", "");
            entry.location     = entryJson.value("location", -1);
            entries.push_back(std::move(entry));
        }
    }

    bool m_loaded = false;
    std::vector<ShaderBindingEntry> m_sharedEntries;
    std::unordered_map<std::string, std::vector<ShaderBindingEntry>> m_entriesByTarget;
    std::unordered_map<GLuint, LocationTable> m_uniformsByProgram;
    const LocationTable* m_activeUniforms = nullptr;
    std::unordered_set<std::string> m_reportedKeys; ///< Keys already warned about.
};

} // namespace detail

/**
 * @brief A uniform symbol that converts to its location in the program last passed to
 *        `Uniforms::useProgram`.
 */
struct LocationRef
{
    const char* cppNamespace = nullptr;
    const char* cppSymbol = nullptr;

    operator GLint() const
    {
        return detail::Registry::instance().location(cppNamespace, cppSymbol);
    }
};

inline std::string rewriteShaderLayoutLocations(const std::string& source, const std::string& targetName)
{
    return detail::Registry::instance().rewriteShaderLayoutLocations(source, targetName);
}

/// Records a linked program's uniform locations. Call once per program, after linking.
inline void registerProgram(GLuint program, const std::string& targetName)
{
    detail::Registry::instance().registerProgram(program, targetName);
}

/// Use instead of glUseProgram so uniform symbols resolve against the right program.
inline void useProgram(GLuint program)
{
    detail::Registry::instance().useProgram(program);
}

#define UNIFORM_LOCATION(namespaceName, symbolName) \
    inline const ::Uniforms::LocationRef symbolName{#namespaceName, #symbolName}

namespace SkyShared {
    UNIFORM_LOCATION(SkyShared, Cubemap);
    UNIFORM_LOCATION(SkyShared, StarRotationMatrix);
    UNIFORM_LOCATION(SkyShared, UseSkyCubemap);
    UNIFORM_LOCATION(SkyShared, MoonTexture);
    UNIFORM_LOCATION(SkyShared, CloudImage);
}

namespace CloudShared {
    UNIFORM_LOCATION(CloudShared, Weather);
    UNIFORM_LOCATION(CloudShared, Shape);
    UNIFORM_LOCATION(CloudShared, ShadowMap);
}

namespace Shadows {
    UNIFORM_LOCATION(Shadows, LightViewProj);
    UNIFORM_LOCATION(Shadows, TexelWorldSize);
    UNIFORM_LOCATION(Shadows, CascadeSplitDepths);
    UNIFORM_LOCATION(Shadows, ShadowMapArray);
}

namespace GBuffer {
    UNIFORM_LOCATION(GBuffer, GAlbedoTex);
    UNIFORM_LOCATION(GBuffer, GNormalTex);
    UNIFORM_LOCATION(GBuffer, GIndicesTex);
    UNIFORM_LOCATION(GBuffer, GRetroTex);
    UNIFORM_LOCATION(GBuffer, GDepthTex);
}

namespace SharedTerrain {
    UNIFORM_LOCATION(SharedTerrain, TerrainGridWorldOrigin);
    UNIFORM_LOCATION(SharedTerrain, TerrainTileWorldSize);
    UNIFORM_LOCATION(SharedTerrain, TerrainHeightArray);
    UNIFORM_LOCATION(SharedTerrain, TerrainRoadArray);
    UNIFORM_LOCATION(SharedTerrain, TerrainWaterArray);
    UNIFORM_LOCATION(SharedTerrain, TerrainSliceValid);
}

namespace Blit {
    UNIFORM_LOCATION(Blit, InputTex);
}

namespace UI {
    UNIFORM_LOCATION(UI, TargetSize);
    UNIFORM_LOCATION(UI, Tex);
}

namespace Preview {
    UNIFORM_LOCATION(Preview, ViewProj);
    UNIFORM_LOCATION(Preview, LightViewProj);
    UNIFORM_LOCATION(Preview, Eye);
    UNIFORM_LOCATION(Preview, Sun);
    UNIFORM_LOCATION(Preview, Around);
    UNIFORM_LOCATION(Preview, Reach);
    UNIFORM_LOCATION(Preview, Shadow);
    UNIFORM_LOCATION(Preview, Materials);
}

namespace MiniMap {
    UNIFORM_LOCATION(MiniMap, Place);
    UNIFORM_LOCATION(MiniMap, Ahead);
    UNIFORM_LOCATION(MiniMap, Anchor);
    UNIFORM_LOCATION(MiniMap, Size);
    UNIFORM_LOCATION(MiniMap, Scale);
    UNIFORM_LOCATION(MiniMap, SeaLevel);
    UNIFORM_LOCATION(MiniMap, Water);
    UNIFORM_LOCATION(MiniMap, Least);
    UNIFORM_LOCATION(MiniMap, Border);
    UNIFORM_LOCATION(MiniMap, Colour);
    UNIFORM_LOCATION(MiniMap, Frame);
    UNIFORM_LOCATION(MiniMap, Glow);
}

namespace Terrain {
    UNIFORM_LOCATION(Terrain, CursorMode);
    UNIFORM_LOCATION(Terrain, HexSize);
    UNIFORM_LOCATION(Terrain, HoveredHex);
    UNIFORM_LOCATION(Terrain, GridColour);
    UNIFORM_LOCATION(Terrain, SeaLevel);
    UNIFORM_LOCATION(Terrain, TerrainDiffuseArray);
    UNIFORM_LOCATION(Terrain, TerrainNormalArray);
    UNIFORM_LOCATION(Terrain, DrawHexGrid);
    UNIFORM_LOCATION(Terrain, TerrainCoverArray);
    UNIFORM_LOCATION(Terrain, CoverLooks);
}

namespace ShadowPass {
    UNIFORM_LOCATION(ShadowPass, LightViewProj);
}

namespace AnimalEye {
    UNIFORM_LOCATION(AnimalEye, LidColours);
}

namespace Lighting {
    UNIFORM_LOCATION(Lighting, NightAmbientFloor);
    UNIFORM_LOCATION(Lighting, HeadlampIntensity);
    UNIFORM_LOCATION(Lighting, HeadlampRange);
    UNIFORM_LOCATION(Lighting, HeadlampEnabled);
    UNIFORM_LOCATION(Lighting, HeadlampPos);
    UNIFORM_LOCATION(Lighting, HeadlampDirection);
    UNIFORM_LOCATION(Lighting, LightCount);
    UNIFORM_LOCATION(Lighting, Lights);
    UNIFORM_LOCATION(Lighting, BlockerCount);
    UNIFORM_LOCATION(Lighting, Blockers);
    UNIFORM_LOCATION(Lighting, SSAOTex);
    UNIFORM_LOCATION(Lighting, Materials);
}

namespace SSAO {
    UNIFORM_LOCATION(SSAO, NoiseTex);
    UNIFORM_LOCATION(SSAO, Radius);
    UNIFORM_LOCATION(SSAO, Bias);
    UNIFORM_LOCATION(SSAO, SampleCount);
    UNIFORM_LOCATION(SSAO, KernelSample);
}

namespace SSAOBlur {
    UNIFORM_LOCATION(SSAOBlur, SSAOInput);
}

namespace Underwater {
    UNIFORM_LOCATION(Underwater, Eye);
}
namespace Ocean {
    UNIFORM_LOCATION(Ocean, Waves);
    UNIFORM_LOCATION(Ocean, WaveOrigin);
    UNIFORM_LOCATION(Ocean, RippleLayers);
    UNIFORM_LOCATION(Ocean, RippleStrength);
    UNIFORM_LOCATION(Ocean, Whitecaps);
    UNIFORM_LOCATION(Ocean, SeaLevel);
    UNIFORM_LOCATION(Ocean, SkyMap);
    UNIFORM_LOCATION(Ocean, Ripples);
    UNIFORM_LOCATION(Ocean, ShoreMap);
    UNIFORM_LOCATION(Ocean, ShoreArea);
    UNIFORM_LOCATION(Ocean, ShoreWave);
    UNIFORM_LOCATION(Ocean, SplashMap);
    UNIFORM_LOCATION(Ocean, SplashArea);
    UNIFORM_LOCATION(Ocean, NightAmbientFloor);
    UNIFORM_LOCATION(Ocean, Cabins);
}

namespace SplashRing {
    UNIFORM_LOCATION(SplashRing, Reach);
}

namespace SplashDrop {
    UNIFORM_LOCATION(SplashDrop, NightAmbientFloor);
}

#undef UNIFORM_LOCATION

} // namespace Uniforms
