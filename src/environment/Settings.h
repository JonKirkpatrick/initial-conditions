/**
 * @file Settings.h
 * @brief Reads settings from a JSON file, one by one, and reports what is wrong with them.
 */

#pragma once

#include <array>
#include <fstream>
#include <glm/glm.hpp>
#include <iostream>
#include <nlohmann/json.hpp>
#include <set>
#include <string>

/** @brief An object in a JSON file. When it goes out of scope, it reports what nobody has read. */
class Settings
{
public:
    /** @brief The whole file. Without a usable one, everything keeps its value. */
    explicit Settings(const std::string& path) : m_name(path)
    {
        std::ifstream file(path);
        if (file.is_open()) m_json = nlohmann::json::parse(file, nullptr, false);
        if (!m_json.is_object()) std::cerr << path << " is missing, or not a list of settings" << std::endl;
    }
    Settings(const Settings&) = delete;
    Settings& operator=(const Settings&) = delete;
    ~Settings()
    {
        if (!m_json.is_object()) return;
        for (const auto& [name, value] : m_json.items())
            if (!m_read.contains(name)) std::cerr << m_name << ": there is no setting " << name << std::endl;
    }

    explicit operator bool() const { return m_json.is_object(); }

    /** @brief The settings inside one of them. */
    Settings part(const std::string& name) { return { m_name + ": " + name, take(name) }; }

    /** @brief The names in it, which count as read. */
    std::set<std::string> names()
    {
        if (!m_json.is_object()) return {};
        for (const auto& [name, value] : m_json.items()) m_read.insert(name);
        return m_read;
    }

    /** @brief Changes a value to that in the file, if it is there and within range. */
    template <typename T>
    void read(const std::string& name, T& value, T least, T most)
    {
        const nlohmann::json found = take(name);
        if (found.is_null()) return;
        if (found.is_number() && found.get<T>() >= least && found.get<T>() <= most) value = found.get<T>();
        else std::cerr << m_name << ": " << name << " must be from " << least << " to " << most << std::endl;
    }

    /** @brief The same for a list of numbers, such as a colour or a range. */
    template <glm::length_t N>
    void read(const std::string& name, glm::vec<N, float>& value, float least, float most)
    {
        const nlohmann::json found = take(name);
        if (found.is_null()) return;
        bool isGood = found.is_array() && found.size() == static_cast<std::size_t>(N);
        for (const nlohmann::json& number : found) isGood = isGood && number.is_number() && number.get<float>() >= least && number.get<float>() <= most;
        if (!isGood)
        {
            std::cerr << m_name << ": " << name << " must be " << N << " numbers from " << least << " to " << most << std::endl;
            return;
        }
        for (glm::length_t i = 0; i < N; ++i) value[i] = found[i].get<float>();
    }

private:
    Settings(std::string name, nlohmann::json json) : m_name(std::move(name)), m_json(std::move(json)) {}

    nlohmann::json take(const std::string& name)
    {
        m_read.insert(name);
        return m_json.is_object() && m_json.contains(name) ? m_json[name] : nlohmann::json();
    }

    std::string           m_name;
    nlohmann::json        m_json;
    std::set<std::string> m_read;
};
