#pragma once

#include <GL/glew.h>
#include <SFML/Graphics.hpp>
#include <SFML/Audio.hpp>
#include <SFML/OpenGL.hpp>
#include "audio/AudioManager.h"
#include "renderer/SpeciesUBO.h"
#include "renderer/MaterialTable.h"
#include "renderer/Model.h"
           
#include <nlohmann/json_fwd.hpp>
#include <map>
#include <cassert>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <unordered_set>
#include <vector>
#include <string>
#include <memory>

/**
 * @brief Pair of texture paths representing diffuse and normal maps for terrain assets.
 */
struct TerrainTexturePaths
{
    std::string diffuse; ///< File path to the diffuse texture map.
    std::string normal;  ///< File path to the normal texture map.
};

/**
 * @brief Centralized resource manager singleton for textures, sounds, shaders, and UBOs.
 * 
 * The Assets class owns and manages all static and runtime resources including 
 * SFML media objects, OpenGL shaders, 2D texture arrays, skybox cubemaps, 
 * species registries, and UBO buffers for rendering systems.
 */
class Assets
{
    std::map<std::string, sf::Texture>                  m_textureMap;          ///< Map of loaded 2D textures keyed by name.
    std::map<std::string, sf::Font>                     m_fontMap;             ///< Map of loaded UI fonts.
    std::map<std::string, sf::SoundBuffer>              m_soundBufferMap;      ///< Map of loaded audio buffers.
    std::map<std::string, sf::Sound>                    m_soundMap;            ///< Map of active sound emitters.
    std::map<std::string, std::unique_ptr<sf::Music>>   m_musicMap;            ///< Map of streaming music tracks.
    std::map<std::string, GLuint>                       m_glProgramMap;        ///< Map of compiled OpenGL program object handles.
    std::vector<TerrainTexturePaths>                    m_terrainTexturePaths; ///< File path registry for terrain texture arrays.
    GLuint                                              m_terrainDiffuseArray = 0; ///< GL handle for terrain diffuse 2D texture array.
    GLuint                                              m_terrainNormalArray = 0;  ///< GL handle for terrain normal 2D texture array.
    SpeciesUBO                                          m_speciesUBO;          ///< Uniform Buffer Object for species data.
    MaterialTable                                       m_materialTable;       ///< The same on the graphics card.
    std::vector<MaterialData>                           m_materials;           ///< CPU copy of the material table.
    std::map<std::string, int>                          m_materialIdMap;       ///< Maps material names to table indices.
    std::map<std::string, std::unique_ptr<Model>>       m_modelMap;            ///< Map of loaded models.
    std::map<std::string, int>                          m_speciesIdMap;        ///< Maps species string identifiers to numeric IDs.
    std::vector<SpeciesData>                            m_speciesRegistry;     ///< Master array of defined species data.

    void addTexture(const std::string& textureName, const std::string& path, bool smooth = false);
    void buildTerrainTextureArrays();
    void releaseTerrainTextures();
    void addFont(const std::string& fontName, const std::string& path);
    void addSound(const std::string& soundName, const std::string& path);
    void addMusic(const std::string& musicName, const std::string& path);
    void addGLProgram(const std::string& name, const std::string& vertPath, const std::string& fragPath);
    void addModel(const std::string& name, const std::string& path);
    int  addMaterial(const std::string& name, const MaterialData& data);
    void addSpecies(const std::string& speciesName, const SpeciesData& speciesData); ///< Replaces the one with that name, if there is one.

    Assets() = default;

private:
    std::string preprocessShaderIncludes(const std::string& filePath, const std::string& targetName);
    std::string preprocessShaderSource(const std::string& filePath, const std::string& targetName);
    std::string preprocessShaderIncludesInternal(const std::string& filePath, std::unordered_set<std::string>& includeStack);
    std::map<std::string, GLuint> m_cubemapMap; ///< Map of loaded GL cubemap handles.

public:

    /**
     * @brief Target mapping specification for loading cube map texture faces.
     */
    struct CubeFaceSpec {
        const char* suffix; ///< File name suffix for the target face (e.g., "_rt", "_lf").
        GLenum target;      ///< OpenGL cube map target enum (e.g., `GL_TEXTURE_CUBE_MAP_POSITIVE_X`).
    };

    /**
     * @brief Reads a 16-bit half-float binary raster file into host memory.
     * @param path File path to the raw binary file.
     * @param[out] width Received pixel grid width.
     * @param[out] height Received pixel grid height.
     * @param[out] pixels Destination buffer for raw 16-bit unsigned pixel values.
     * @return `true` if file read succeeded, `false` otherwise.
     */
    bool readRawHalfFile(const std::filesystem::path& path, int& width, int& height, std::vector<uint16_t>& pixels);

    /**
     * @brief Gets the thread-safe global instance of the Assets manager.
     * @return Reference to the global Assets singleton instance.
     */
    static Assets& Instance();

    Assets(const Assets&) = delete;
    Assets& operator=(const Assets&) = delete;

    /// @name Asset Initialization & Loading
    /// @{

    /**
     * @brief Loads assets from a master configuration asset file.
     * @param path Path to asset specification file.
     */
    void loadFromFile(const std::string& path);

    /**
     * @brief Parses and registers species definitions from a JSON configuration file.
     * @param path Path to species JSON file.
     */
    void loadFromSpeciesJSON(const std::string& path);

    /**
     * @brief Parses and registers material definitions from a JSON configuration file.
     * @param path Path to material JSON file.
     */
    void loadFromMaterialJSON(const std::string& path);

    /**
     * @brief Flushes pending species registrations into GPU UBO structures.
     */
    void finalizeSpeciesBuffer();

    /// @}

    /// @name Asset Loaders & Accessors
    /// @{

    /**
     * @brief Retrieves a 2D texture by name.
     * @param textureName Registered texture identifier.
     * @return Const reference to loaded `sf::Texture`.
     */
    const sf::Texture& getTexture(const std::string& textureName) const;

    /**
     * @brief Retrieves a font by name.
     * @param fontName Registered font identifier.
     * @return Const reference to `sf::Font`.
     */
    const sf::Font& getFont(const std::string& fontName) const;

    /**
     * @brief Retrieves a sound instance by name.
     * @param soundName Registered sound identifier.
     * @return Reference to `sf::Sound`.
     */
    sf::Sound& getSound(const std::string& soundName);

    /** @brief Retrieves the samples of a sound, to play it more than once at a time. Null if it is not loaded. */
    const sf::SoundBuffer* findSoundBuffer(const std::string& soundName) const;

    /**
     * @brief Retrieves a music stream by name.
     * @param musicName Registered music track identifier.
     * @return Reference to `sf::Music`.
     */
    sf::Music& getMusic(const std::string& musicName);

    /**
     * @brief Loads 6 cube face textures from a folder and registers a GL Cubemap texture handle.
     * @param name Name identifier to assign to the cubemap.
     * @param folderPath Path to folder containing cube face images.
     */
    void addCubemap(const std::string& name, const std::filesystem::path& folderPath);

    /**
     * @brief Retrieves an OpenGL Cubemap handle by name.
     * @param name Registered cubemap identifier.
     * @return OpenGL texture handle (`GLuint`).
     */
    GLuint getCubemap(const std::string& name) const;

    /**
     * @brief Retrieves a compiled OpenGL shader program handle by name.
     * @param name Registered GL program identifier.
     * @return OpenGL program handle (`GLuint`).
     */
    GLuint getGLProgram(const std::string& name) const;

    /**
     * @brief Retrieves a model by name.
     * @param name Name given to the model in assets.txt.
     * @return The model, or `nullptr` if it is missing or failed to load.
     */
    const Model* getModel(const std::string& name) const;

    /** @brief Loads one that isn't in assets.txt, such as a landmark that the player's agent has made. */
    void learnModel(const std::string& name, const std::string& path) { addModel(name, path); }

    /**
     * @brief Adds an animal while the game runs, or replaces the model, the colours and the eyes of the one with that name.
     *
     * Whoever still holds the model that is replaced must let go of it before drawing again.
     * @return `false` if the model can't be read or there is no room. Then nothing is replaced, except perhaps colours.
     */
    bool learnCritter(const std::string& name, const std::string& path, const SpeciesData& eye);

    /** @brief Makes the look of a pair of eyes known, or replaces it. Returns its id, or -1 if there is no room. */
    int learnEyes(const std::string& name, const SpeciesData& eye);

    /** @brief Eyes from an entry of species.json. Throws what nlohmann::json throws if something is missing. */
    static SpeciesData readSpecies(const nlohmann::json& entry);

    /**
     * @brief Index of a named material for a mesh that is made in code, adding it if it is new. -1 if there is no room.
     */
    int useMaterial(const std::string& name, const MaterialData& data) { return addMaterial(name, data); }

    /// @}

    /// @name GPU Buffer & Array Handles
    /// @{

    /**
     * @brief Gets the OpenGL texture handle for the terrain diffuse 2D texture array.
     * @return `GLuint` handle to `GL_TEXTURE_2D_ARRAY`.
     */
    GLuint getTerrainDiffuseArray() const { return m_terrainDiffuseArray; }

    /**
     * @brief Gets the OpenGL texture handle for the terrain normal 2D texture array.
     * @return `GLuint` handle to `GL_TEXTURE_2D_ARRAY`.
     */
    GLuint getTerrainNormalArray()  const { return m_terrainNormalArray;  }

    /**
     * @brief Queries the numeric identifier for a registered species name.
     * @param speciesName Registered string identifier of the species.
     * @return Integer ID corresponding to the species.
     */
    int getSpeciesId(const std::string& speciesName) const;

    /**
     * @brief Accesses the species UBO wrapper.
     * @return Const reference to `SpeciesUBO`.
     */
    const SpeciesUBO& getSpeciesUBO() const {
        return m_speciesUBO;
    };

    /** @brief The materials, for the lighting shader. */
    const MaterialTable& getMaterials() const { return m_materialTable; }

    /// @}
};