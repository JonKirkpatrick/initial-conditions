#include <GL/glew.h>
#include "core/Assets.h"
#include "renderer/ShaderLocations.h"
#include "renderer/gl/RenderTypes.h"
#include <SFML/Graphics.hpp>
#include <SFML/Audio.hpp>
#include <SFML/OpenGL.hpp>
#include <algorithm>
#include <map>
#include <cmath>
#include <cassert>
#include <iostream>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <nlohmann/json.hpp>

static constexpr std::array<Assets::CubeFaceSpec, 6> SKY_CUBEMAP_FACES = {{
    {"right",  GL_TEXTURE_CUBE_MAP_POSITIVE_X},
    {"left",   GL_TEXTURE_CUBE_MAP_NEGATIVE_X},
    {"up",     GL_TEXTURE_CUBE_MAP_POSITIVE_Y},
    {"down",   GL_TEXTURE_CUBE_MAP_NEGATIVE_Y},
    {"back",   GL_TEXTURE_CUBE_MAP_POSITIVE_Z},
    {"front",  GL_TEXTURE_CUBE_MAP_NEGATIVE_Z},
}};

namespace {

struct UniformBlockSlot
{
    const char* name;
    GLuint      bindingPoint;
};

// GLSL 4.10 cannot assign block slots in the shader, so they are set after linking.
constexpr UniformBlockSlot UNIFORM_BLOCK_SLOTS[] = {
    {"CameraData",      CameraBlock::kBindingPoint},
    {"EnvironmentData", EnvironmentBlock::kBindingPoint},
    {"AtmosphereData",  AtmosphereBlock::kBindingPoint},
    {"SpeciesTable",    SpeciesUBO::kBindingPoint},
    {"OrbFancyTable",   OrbFancyUBO::kBindingPoint},
};

void bindUniformBlocks(GLuint program)
{
    for (const auto& slot : UNIFORM_BLOCK_SLOTS)
    {
        const GLuint index = glGetUniformBlockIndex(program, slot.name);
        if (index != GL_INVALID_INDEX)
        {
            glUniformBlockBinding(program, index, slot.bindingPoint);
        }
    }
}

} // namespace

Assets& Assets::Instance()
{
    static Assets assets;
    return assets;
}

void Assets::addCubemap(const std::string& name, const std::filesystem::path& folderPath)
{
    GLuint textureID;
    glGenTextures(1, &textureID);
    glBindTexture(GL_TEXTURE_CUBE_MAP, textureID);

    int width = 0, height = 0;
    std::vector<uint16_t> pixels;

    // Loop through the 6 specifications, load them, and upload them to the GPU
    for (const auto& face : SKY_CUBEMAP_FACES)
    {
        // Construct the filename dynamically (e.g., "path/to/folder/right.raw")
        std::filesystem::path facePath = folderPath / (std::string(face.suffix) + ".raw");

        if (!readRawHalfFile(facePath, width, height, pixels))
        {
            std::cerr << "Failed to load cubemap face: " << facePath << std::endl;
            glDeleteTextures(1, &textureID);
            return;
        }

        // Upload 16-bit half-float RGB texture data directly to OpenGL
        glTexImage2D(
            face.target, 0, GL_RGB16F, width, height, 0, 
            GL_RGB, GL_HALF_FLOAT, pixels.data()
        );
    }

    // Set cubemap filtering parameters
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    // Save it in our map!
    m_cubemapMap[name] = textureID;
}

GLuint Assets::getCubemap(const std::string& name) const
{
    assert(m_cubemapMap.find(name) != m_cubemapMap.end());
    return m_cubemapMap.at(name);
}

bool Assets::readRawHalfFile(const std::filesystem::path& path,
                        int& width,
                        int& height,
                        std::vector<uint16_t>& pixels) // Using uint16_t for 16-bit half-floats
{
    // 1. Open the file and check size
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
    {
        std::cerr << "Could not open RAW file: " << path << std::endl;
        return false;
    }

    const std::streamsize fileSize = file.tellg();
    file.seekg(0, std::ios::beg);

    // 2. Calculate dimensions assuming 3 channels (RGB) of 16-bit (2 bytes) data
    // Total bytes = width * height * 3 channels * 2 bytes per channel
    const size_t totalPixels = static_cast<size_t>(fileSize) / (3 * sizeof(uint16_t));
    
    // Assuming square cubemap faces (width == height)
    width = static_cast<int>(std::sqrt(totalPixels));
    height = width;

    // Sanity check to ensure the file size matches a perfect square RGB layout
    if (static_cast<size_t>(width) * static_cast<size_t>(height) * 3 * sizeof(uint16_t) != static_cast<size_t>(fileSize))
    {
        std::cerr << "Error: RAW file size does not match expected square 3-channel layout: " << path << std::endl;
        return false;
    }

    // 3. Read the payload
    pixels.resize(totalPixels * 3);
    file.read(reinterpret_cast<char*>(pixels.data()), fileSize);
    
    if (!file)
    {
        std::cerr << "Could not read RAW pixel payload: " << path << std::endl;
        return false;
    }

    return true;
}

bool Assets::readRawFloatFile(const std::filesystem::path& path,
                        int& width,
                        int& height,
                        std::vector<float>& values)
{
    // 1. Open the file and check size
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
    {
        std::cerr << "Could not open RAW float file: " << path << std::endl;
        return false;
    }

    const std::streamsize fileSize = file.tellg();
    file.seekg(0, std::ios::beg);

    // 2. Single-channel float32, assumed square (monolithic mosaic, no header).
    const size_t totalTexels = static_cast<size_t>(fileSize) / sizeof(float);

    width = static_cast<int>(std::sqrt(totalTexels));
    height = width;

    if (static_cast<size_t>(width) * static_cast<size_t>(height) * sizeof(float) != static_cast<size_t>(fileSize))
    {
        std::cerr << "Error: RAW float file size does not match expected square single-channel layout: " << path << std::endl;
        return false;
    }

    // 3. Read the payload
    values.resize(totalTexels);
    file.read(reinterpret_cast<char*>(values.data()), fileSize);

    if (!file)
    {
        std::cerr << "Could not read RAW float payload: " << path << std::endl;
        return false;
    }

    return true;
}

void Assets::addHeightArray(const std::string& heightArrayName, const std::string& path)
{
    HeightArray ha;

    if (!readRawFloatFile(path, ha.width, ha.height, ha.data))
    {
        std::cerr << "Failed to load height array: " << path << std::endl;
        return;
    }

    glGenTextures(1, &ha.textureId);
    glBindTexture(GL_TEXTURE_2D, ha.textureId);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, ha.width, ha.height, 0,
                 GL_RED, GL_FLOAT, ha.data.data());

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindTexture(GL_TEXTURE_2D, 0);

    m_heightArrayMap[heightArrayName] = std::move(ha);
}

void Assets::addTexture(const std::string& textureName, const std::string& path, bool smooth)
{
    m_textureMap[textureName] = sf::Texture();

    if (!m_textureMap[textureName].loadFromFile(path))
    {
        std::cerr << "Could not load texture file: " << path << std::endl;
        m_textureMap.erase(textureName);
    }
    else
    {
        m_textureMap[textureName].setSmooth(smooth);
    }
}

void Assets::addFont(const std::string& fontName, const std::string& path)
{
    m_fontMap[fontName] = sf::Font();
    if (!m_fontMap[fontName].openFromFile(path))
    {
        std::cerr << "Could not load font file: " << path << std::endl;
        m_fontMap.erase(fontName);
    }
}

void Assets::loadFromFile(const std::string& path)
{
    std::ifstream file(path);
    std::string str;
    while (file.good())
    {
        file >> str;
           
        if (str == "Texture")
        {
            std::string name, path;
            file >> name >> path;
            addTexture(name, path, false);
        }
        else if (str == "HeightArray")
        {
            std::string name, path;
            file >> name >> path;
            addHeightArray(name, path);
            std::cout << "Loaded height array: " << name << " from " << path << std::endl;
        }
        else if (str == "Font")
        {
            std::string name, path;
            file >> name >> path;
            addFont(name, path);
        }
        else if (str == "Sound")
        {
            std::string name, path;
            file >> name >> path;
            addSound(name, path);
        }
        else if (str == "Music")
        {
            std::string name, path;
            file >> name >> path;
            addMusic(name, path);
        }
        else if (str == "Shader")
        {
            std::string name, path;
            file >> name >> path;
            addShader(name, path);
            std::cout << "Loaded shader: " << name << " from " << path << std::endl;
        }
        else if (str == "Cubemap")
        {
            std::string name, folderPath;
            file >> name >> folderPath;
            addCubemap(name, folderPath);
            std::cout << "Loaded cubemap: " << name << " from " << folderPath << std::endl;
        }
        else if (str == "Model")
        {
            std::string name, path;
            file >> name >> path;
            addModel(name, path);
        }
        else if (str == "GLProgram")
        {
            std::string name, vertPath, fragPath;
            file >> name >> vertPath >> fragPath;
            addGLProgram(name, vertPath, fragPath);
            std::cout << "Loaded GL program: " << name << std::endl;
        }
        else if (str == "#") // Comment line, skip the rest of the line
        {
            std::string comment;
            std::getline(file, comment);
        }
        else
        {
            std::cerr << "Unknown Asset Type: " << str << std::endl;
        }
    }
}

void Assets::loadFromMaterialJSON(const std::string& path)
{
    std::ifstream file(path);
    if (!file.is_open())
    {
        std::cerr << "Failed to open material file: " << path << std::endl;
        return;
    }

    nlohmann::json j;
    try { file >> j; }
    catch (const nlohmann::json::parse_error& e)
    {
        std::cerr << "Material JSON parse error: " << e.what() << std::endl;
        return;
    }

    m_materials.clear();
    m_materialIdMap.clear();

    m_terrainTexturePaths.clear();
    m_terrainTexturePaths.reserve(j.size());

    for (const auto& entry : j)
    {
        const std::string name = entry.at("name");
        const auto& tint = entry.at("albedoTint");

        MaterialData m{};
        m.albedoTint          = { tint["r"], tint["g"], tint["b"], tint["a"] };
        m.roughness           = entry.at("roughness");
        m.metallic            = entry.at("metallic");
        m.emissiveIntensity   = entry.value("emissiveIntensity", 0.0f);
        m.specularReflectance = entry.value("specularReflectance", 0.04f);

        m_materialIdMap[name] = static_cast<int>(m_materials.size());
        m_materials.push_back(m);

        // --- Store Texture Paths for sampler2DArray ---
        TerrainTexturePaths texPaths{};
        if (entry.contains("textures"))
        {
            const auto& tex = entry.at("textures");
            texPaths.diffuse = tex.value("diffuse", "");
            texPaths.normal  = tex.value("normal", "");
        }
        m_terrainTexturePaths.push_back(texPaths);

        std::cout << "Loaded material: " << name << " (index " << m_materials.size() - 1 << ")" << std::endl;
    }

    // 1. Upload the table
    m_materialTable.upload(m_materials);

    // 2. Build GPU sampler2DArray textures (Layer i corresponds directly to Material Index i)
    buildTerrainTextureArrays();
}

int Assets::addMaterial(const std::string& name, const MaterialData& data)
{
    if (const auto it = m_materialIdMap.find(name); it != m_materialIdMap.end())
    {
        const MaterialData& existing = m_materials[it->second];
        if (existing.albedoTint != data.albedoTint || existing.roughness != data.roughness
            || existing.metallic != data.metallic)
        {
            std::cerr << "Material " << name << " is defined twice with different settings; "
                      << "keeping the first" << std::endl;
        }
        return it->second;
    }

    if (m_materials.size() >= MaterialTable::MOST) return -1;

    const int index = static_cast<int>(m_materials.size());
    m_materialIdMap[name] = index;
    m_materials.push_back(data);
    m_materialTable.updateOne(index, data);
    std::cout << "Loaded material: " << name << " (index " << index << ")" << std::endl;
    return index;
}

void Assets::addModel(const std::string& name, const std::string& path)
{
    auto model = std::make_unique<Model>();
    if (model->loadFromFile(path, [this](const std::string& material, const MaterialData& data)
                                  { return addMaterial(material, data); }))
    {
        m_modelMap[name] = std::move(model);
    }
}

bool Assets::learnCritter(const std::string& name, const std::string& path, const SpeciesData& eye)
{
    if (!m_speciesIdMap.contains(name) && m_speciesRegistry.size() >= SpeciesUBO::kMaxEntries) return false;

    auto model = std::make_unique<Model>();
    const bool loaded = model->loadFromFile(path, [this](const std::string& material, const MaterialData& data)
    {
        const auto known = m_materialIdMap.find(material);
        if (known == m_materialIdMap.end()) return addMaterial(material, data);
        m_materials[known->second] = data;
        m_materialTable.updateOne(known->second, data);
        return known->second;
    });
    if (!loaded) return false;

    m_modelMap[name] = std::move(model);
    addSpecies(name, eye);
    finalizeSpeciesBuffer();
    return true;
}

const Model* Assets::getModel(const std::string& name) const
{
    const auto it = m_modelMap.find(name);
    return it != m_modelMap.end() ? it->second.get() : nullptr;
}

SpeciesData Assets::readSpecies(const nlohmann::json& entry)
{
    const auto& iris    = entry.at("eye").at("iris");
    const auto& sclera  = entry.at("eye").at("sclera");
    const auto& tapetum = entry.at("eye").at("tapetum");

    SpeciesData data;
    data.irisColourAndRadius      = { iris.at("r"),    iris.at("g"),    iris.at("b"),    iris.at("radius")   };
    data.scleraColour             = { sclera.at("r"),  sclera.at("g"),  sclera.at("b"),  sclera.at("w")      };
    data.tapetumColourAndPresence = { tapetum.at("r"), tapetum.at("g"), tapetum.at("b"), tapetum.at("presence") };
    return data;
}

void Assets::loadFromSpeciesJSON(const std::string& path)
{
    std::ifstream file(path);
    if (!file.is_open())
    {
        std::cerr << "Failed to open species file: " << path << std::endl;
        return;
    }

    nlohmann::json j;
    try { file >> j; }
    catch (const nlohmann::json::parse_error& e)
    {
        std::cerr << "Species JSON parse error: " << e.what() << std::endl;
        return;
    }

    for (const auto& entry : j)
    {
        const std::string name = entry.at("name");

        const SpeciesData data = readSpecies(entry);

        // --- Textures (array index == species index from addSpecies) ---
        // Only those that are also orbs have any, and they come first
        if (entry.contains("textures"))
        {
            const auto& tex = entry.at("textures");
            m_speciesTexturePaths.push_back({ tex.at("diffuse"), tex.at("normal") });
            buildSpeciesTextureArrays(); // Rebuild the texture arrays after adding new textures
        }

        addSpecies(name, data);
        std::cout << "Loaded species: " << name << std::endl;
    }
}

void Assets::loadFromOrbFancyJSON(const std::string& path)
{
    std::ifstream file(path);
    if (!file.is_open())
    {
        std::cerr << "Failed to open orb fancy file: " << path << std::endl;
        return;
    }

    nlohmann::json j;
    try { file >> j; }
    catch (const nlohmann::json::parse_error& e)
    {
        std::cerr << "Orb fancy JSON parse error: " << e.what() << std::endl;
        return;
    }

    std::vector<OrbFancyShape> shapes;
    std::vector<std::string>   texturePaths; // Array layer == index in this list

    const auto readVec3 = [](const nlohmann::json& v) { return glm::vec3(v.at(0), v.at(1), v.at(2)); };
    const auto colourOf = [&](const nlohmann::json& surface)
    {
        return glm::vec4(surface.contains("colour") ? readVec3(surface["colour"]) : glm::vec3(1.0f), 1.0f);
    };
    const auto layerOf = [&](const nlohmann::json& surface, const char* key)
    {
        if (!surface.contains(key)) return -1.0f;
        const std::string texture = surface[key];
        const auto it = std::find(texturePaths.begin(), texturePaths.end(), texture);
        const auto layer = it - texturePaths.begin();
        if (it == texturePaths.end()) texturePaths.push_back(texture);
        return static_cast<float>(layer);
    };

    for (const auto& entry : j)
    {
        const std::string name = entry.at("name");
        const auto& body    = entry.at("body");
        const auto& part    = entry.at("part");
        const auto& eyes    = entry.at("eyes");
        const auto& tapetum = entry.at("tapetum");

        // White eye with a blue iris reaching 28.7 degrees from its centre, as in MushroomEyeball.jpg
        SpeciesData eye;
        eye.irisColourAndRadius      = { 0.0f, 0.0f, 1.0f, 0.123f };
        eye.scleraColour             = { 1.0f, 1.0f, 1.0f, 0.0f };
        eye.tapetumColourAndPresence = { tapetum["r"], tapetum["g"], tapetum["b"], tapetum["presence"] };
        const auto speciesIdx = static_cast<float>(m_speciesRegistry.size());
        addSpecies("Fancy" + name, eye);

        OrbFancyShape shape{};
        shape.bodyScaleAndEyeRadius = glm::vec4(readVec3(body.at("scale")), eyes.at("radius").get<float>());
        shape.eyeCentreAndSpecies   = glm::vec4(readVec3(eyes.at("centre")), speciesIdx);
        shape.partCentreAndPitch    = glm::vec4(readVec3(part.at("centre")), glm::radians(part.at("pitch").get<float>()));
        shape.partScale             = glm::vec4(readVec3(part.at("scale")), 0.0f);
        shape.bodyColour            = colourOf(body);
        shape.partColour            = colourOf(part);
        shape.textureLayers.x       = layerOf(body, "diffuse");
        shape.textureLayers.y       = layerOf(body, "normal");
        shape.textureLayers.z       = layerOf(part, "diffuse");
        shape.textureLayers.w       = layerOf(part, "normal");
        shape.computeBounds();
        shapes.push_back(shape);
        m_orbFancyNames.push_back(name);
        m_orbFancyTitles.push_back(entry.value("title", ""));
        m_orbFancyNicknames.push_back(entry.value("nickname", ""));
        m_orbFancyHover.push_back(entry.value("hover", 0.0f));

        std::cout << "Loaded orb fancy: " << name << std::endl;
    }

    m_orbFancyUBO.upload(shapes);
    m_orbFancyShapes = std::move(shapes);
    buildOrbFancyTextureArray(texturePaths);
}

void Assets::buildOrbFancyTextureArray(const std::vector<std::string>& paths)
{
    glGenTextures(1, &m_orbFancyTextures);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_orbFancyTextures);

    sf::Vector2u size;
    for (std::size_t layer = 0; layer < paths.size(); ++layer)
    {
        sf::Image image;
        if (!image.loadFromFile(paths[layer]))
        {
            std::cerr << "Failed to load orb fancy texture: " << paths[layer] << std::endl;
            continue;
        }

        if (size == sf::Vector2u()) // The first image sets the size of every layer
        {
            size = image.getSize();
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, size.x, size.y, paths.size(),
                         0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        }
        else if (image.getSize() != size)
        {
            std::cerr << "Orb fancy texture size mismatch: " << paths[layer] << std::endl;
            continue;
        }

        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, size.x, size.y, 1,
                        GL_RGBA, GL_UNSIGNED_BYTE, image.getPixelsPtr());
    }

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (size != sf::Vector2u()) glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
}

void Assets::buildSpeciesTextureArrays()
{
    // Load first image to establish dimensions — all layers must match
    sf::Image probe;
    if (!probe.loadFromFile(m_speciesTexturePaths[0].diffuse))
    {
        std::cerr << "Failed to load probe texture for array dimensions" << std::endl;
        return;
    }

    const GLsizei width  = static_cast<GLsizei>(probe.getSize().x);
    const GLsizei height = static_cast<GLsizei>(probe.getSize().y);
    const GLsizei layers = static_cast<GLsizei>(m_speciesTexturePaths.size());

    auto uploadArray = [&](GLuint& texID,
                           auto pathSelector) // pathSelector: SpeciesTexturePaths -> std::string
    {
        glGenTextures(1, &texID);
        glBindTexture(GL_TEXTURE_2D_ARRAY, texID);

        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8,
                     width, height, layers,
                     0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

        for (GLsizei i = 0; i < layers; ++i)
        {
            sf::Image img;
            const std::string& imgPath = pathSelector(m_speciesTexturePaths[i]);
            if (!img.loadFromFile(imgPath))
            {
                std::cerr << "Failed to load species texture layer " << i
                          << ": " << imgPath << std::endl;
                continue;
            }

            if (static_cast<GLsizei>(img.getSize().x) != width ||
                static_cast<GLsizei>(img.getSize().y) != height)
            {
                std::cerr << "Species texture size mismatch at layer " << i
                          << " (" << imgPath << ") — skipping" << std::endl;
                continue;
            }

            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0,
                            0, 0, i,           // x, y, layer offset
                            width, height, 1,  // width, height, one layer
                            GL_RGBA, GL_UNSIGNED_BYTE, img.getPixelsPtr());
        }

        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);

        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    };

    uploadArray(m_speciesDiffuseArray, [](const SpeciesTexturePaths& p){ return p.diffuse; });
    uploadArray(m_speciesNormalArray,  [](const SpeciesTexturePaths& p){ return p.normal;  });

    std::cout << "Built species texture arrays: "
              << layers << " layers at "
              << width << "x" << height << std::endl;
}

void Assets::releaseSpeciesTextures()
{
    if (m_speciesDiffuseArray) { glDeleteTextures(1, &m_speciesDiffuseArray); m_speciesDiffuseArray = 0; }
    if (m_speciesNormalArray)  { glDeleteTextures(1, &m_speciesNormalArray);  m_speciesNormalArray  = 0; }
}

void Assets::buildTerrainTextureArrays()
{
    releaseTerrainTextures();

    if (m_terrainTexturePaths.empty()) return;

    // Find the first valid diffuse image to probe array dimensions
    sf::Image probe;
    std::string probePath;
    for (const auto& paths : m_terrainTexturePaths)
    {
        if (!paths.diffuse.empty()) { probePath = paths.diffuse; break; }
    }

    if (probePath.empty() || !probe.loadFromFile(probePath))
    {
        std::cerr << "Failed to load probe texture for terrain array dimensions" << std::endl;
        return;
    }

    const GLsizei width  = static_cast<GLsizei>(probe.getSize().x);
    const GLsizei height = static_cast<GLsizei>(probe.getSize().y);
    const GLsizei layers = static_cast<GLsizei>(m_terrainTexturePaths.size());

    auto uploadArray = [&](GLuint& texID, auto pathSelector)
    {
        glGenTextures(1, &texID);
        glBindTexture(GL_TEXTURE_2D_ARRAY, texID);

        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8,
                     width, height, layers,
                     0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

        for (GLsizei i = 0; i < layers; ++i)
        {
            const std::string& imgPath = pathSelector(m_terrainTexturePaths[i]);
            if (imgPath.empty()) continue; // Skip layers that don't use terrain textures

            sf::Image img;
            if (!img.loadFromFile(imgPath))
            {
                std::cerr << "Failed to load terrain texture layer " << i
                          << ": " << imgPath << std::endl;
                continue;
            }

            if (static_cast<GLsizei>(img.getSize().x) != width ||
                static_cast<GLsizei>(img.getSize().y) != height)
            {
                std::cerr << "Terrain texture size mismatch at layer " << i
                          << " (" << imgPath << ") — skipping" << std::endl;
                continue;
            }

            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0,
                            0, 0, i,           // x, y, layer offset
                            width, height, 1,  // width, height, single layer
                            GL_RGBA, GL_UNSIGNED_BYTE, img.getPixelsPtr());
        }

        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);

        // Apply Anisotropic Filtering
        if (GLEW_EXT_texture_filter_anisotropic)
        {
            float maxAniso = 0.0f;
            glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
            glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT, maxAniso);
        }

        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    };

    uploadArray(m_terrainDiffuseArray, [](const TerrainTexturePaths& p){ return p.diffuse; });
    uploadArray(m_terrainNormalArray,  [](const TerrainTexturePaths& p){ return p.normal;  });

    std::cout << "Built terrain texture arrays: " << layers << " layers ("
              << width << "x" << height << ")" << std::endl;
}

void Assets::releaseTerrainTextures()
{
    if (m_terrainDiffuseArray) { glDeleteTextures(1, &m_terrainDiffuseArray); m_terrainDiffuseArray = 0; }
    if (m_terrainNormalArray)  { glDeleteTextures(1, &m_terrainNormalArray);  m_terrainNormalArray  = 0; }
}

const sf::Texture& Assets::getTexture(const std::string& textureName) const
{
    assert(m_textureMap.find(textureName) != m_textureMap.end());
    return m_textureMap.at(textureName);
}

const HeightArray& Assets::getHeightArray(const std::string& heightArrayName) const
{
    assert(m_heightArrayMap.find(heightArrayName) != m_heightArrayMap.end());
    return m_heightArrayMap.at(heightArrayName);
}
           
const sf::Font& Assets::getFont(const std::string& fontName) const
{
    assert(m_fontMap.find(fontName) != m_fontMap.end());
    return m_fontMap.at(fontName);
}

const std::map<std::string, sf::Texture>& Assets::getTextures() const
{
    return m_textureMap;
}

void Assets::addSound(const std::string& soundName, const std::string& path)
{
    auto [bufIt, bufInserted] = m_soundBufferMap.emplace(soundName, sf::SoundBuffer{});
           
    if (!bufIt->second.loadFromFile(path))
    {
        std::cerr << "Could not load sound file: " << path << std::endl;
        if (bufInserted) { m_soundBufferMap.erase(bufIt); }
        return;
    }

    auto [sndIt, sndInserted] =
        m_soundMap.emplace(std::piecewise_construct,
            std::forward_as_tuple(soundName),
            std::forward_as_tuple(bufIt->second));

    AudioManager::Instance().sfx.registerSound(&sndIt->second);
}

void Assets::addMusic(const std::string& name, const std::string& path)
{
    auto m = std::make_unique<sf::Music>();
    if (!m->openFromFile(path)) return;
    AudioManager::Instance().music.registerMusic(m.get());
    m_musicMap.emplace(name, std::move(m));
}

void Assets::addShader(const std::string& shaderName, const std::string& path)
{
    auto shader = std::make_unique<sf::Shader>();
    
    std::string processedSource = preprocessShaderSource(path, shaderName);
    
    if (!shader->loadFromMemory(processedSource, sf::Shader::Type::Fragment)) return;
    m_shaderMap.emplace(shaderName, std::move(shader));
}

std::string Assets::preprocessShaderIncludes(const std::string& filePath, const std::string& targetName)
{
    std::unordered_set<std::string> visitedFiles;
    return Uniforms::rewriteShaderLayoutLocations(preprocessShaderIncludesInternal(filePath, visitedFiles), targetName);
}

std::string Assets::preprocessShaderSource(const std::string& filePath, const std::string& targetName)
{
    return preprocessShaderIncludes(filePath, targetName);
}

std::string Assets::preprocessShaderIncludesInternal(const std::string& filePath, 
                                                     std::unordered_set<std::string>& visitedFiles)
{
    // 1. If we've already processed this exact file for this shader, completely skip it!
    if (visitedFiles.count(filePath)) {
        return ""; 
    }

    std::ifstream file(filePath);
    if (!file.is_open()) {
        std::cerr << "Warning: Could not open shader include: " << filePath << "\n";
        return "";
    }

    // 2. Mark this file as visited so it can never be processed again in this compilation run
    visitedFiles.insert(filePath);

    std::string result;
    std::string line;
    std::string baseDir = "shaders/";
    
    while (std::getline(file, line)) {
        size_t includePos = line.find("#include");
        if (includePos != std::string::npos) {
            size_t quoteStart = line.find('"', includePos);
            size_t quoteEnd = line.find('"', quoteStart + 1);
            
            if (quoteStart != std::string::npos && quoteEnd != std::string::npos) {
                std::string includePath = line.substr(quoteStart + 1, quoteEnd - quoteStart - 1);
                std::string fullIncludePath = baseDir + includePath;
                
                // 3. Recursively parse, carrying the exact same tracking set downwards
                result += preprocessShaderIncludesInternal(fullIncludePath, visitedFiles) + "\n";
                continue;
            }
        }
        result += line + "\n";
    }
    
    return result;
}

void Assets::addGLProgram(const std::string& name,
                           const std::string& vertPath,
                           const std::string& fragPath)
{
    auto compile = [&](GLenum type, const std::string& path) -> GLuint {
        std::string src = preprocessShaderSource(path, name);
        const char* c = src.c_str();
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &c, nullptr);
        glCompileShader(s);
        GLint ok;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024];
            glGetShaderInfoLog(s, 1024, nullptr, log);
            std::cerr << "Shader compile error (" << path << "):\n" 
                      << log << std::endl;
        }
        return s;
    };

    GLuint vert = compile(GL_VERTEX_SHADER,   vertPath);
    GLuint frag = compile(GL_FRAGMENT_SHADER, fragPath);

    GLuint program = glCreateProgram();
    glAttachShader(program, vert);
    glAttachShader(program, frag);
    glLinkProgram(program);

    GLint ok;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(program, 1024, nullptr, log);
        std::cerr << "Program link error (" << name << "):\n" 
                  << log << std::endl;
    } else {
        bindUniformBlocks(program);
        Uniforms::registerProgram(program, name);
    }

    glDeleteShader(vert);
    glDeleteShader(frag);

    m_glProgramMap[name] = program;
}

void Assets::addSpecies(const std::string& name, const SpeciesData& data)
{
    if (const auto known = m_speciesIdMap.find(name); known != m_speciesIdMap.end())
    {
        m_speciesRegistry[known->second] = data;
        return;
    }
    // The current size of the registry vector naturally becomes the ID (0, 1, 2...)
    int assignedId = static_cast<int>(m_speciesRegistry.size());
    m_speciesIdMap[name] = assignedId;
    m_speciesRegistry.push_back(data);
}

int Assets::getSpeciesId(const std::string& name) const
{
    auto it = m_speciesIdMap.find(name);
    assert(it != m_speciesIdMap.end() && "Species name not found!");
    return it->second;
}

std::string Assets::getSpeciesName(int speciesId) const
{
    for (const auto& [name, id] : m_speciesIdMap)
        if (id == speciesId) return name;
    return {};
}

void Assets::finalizeSpeciesBuffer()
{
    if (!m_speciesRegistry.empty())
    {
        m_speciesUBO.upload(m_speciesRegistry);
        std::cout << "Successfully generated Species UBO with " 
                  << m_speciesRegistry.size() << " entries.\n";
    }
}

GLuint Assets::getGLProgram(const std::string& name) const
{
    assert(m_glProgramMap.find(name) != m_glProgramMap.end());
    return m_glProgramMap.at(name);
}

const sf::SoundBuffer* Assets::findSoundBuffer(const std::string& soundName) const
{
    const auto it = m_soundBufferMap.find(soundName);
    return it == m_soundBufferMap.end() ? nullptr : &it->second;
}

sf::Sound& Assets::getSound(const std::string& soundName)
{
    assert(m_soundMap.find(soundName) != m_soundMap.end());
    return m_soundMap.at(soundName);
}

sf::Music& Assets::getMusic(const std::string& musicName)
{
    assert(m_musicMap.find(musicName) != m_musicMap.end());
    return *(m_musicMap.at(musicName));
}

sf::Shader& Assets::getShader(const std::string& shaderName)
{
    assert(m_shaderMap.find(shaderName) != m_shaderMap.end());
    return *(m_shaderMap.at(shaderName));
}