#include "scenes/Overlay.h"
#include "audio/SeaSounds.h"
#include "core/Assets.h"
#include "core/WorldCoordinates.hpp"
#include "ecs/EntityManager.hpp"
#include "environment/Astro.hpp"
#include "environment/Heading.h"
#include "environment/Weather.h"
#include "renderer/AmbientOcclusion.h"
#include "scenes/Animals.h"
#include "scenes/Orbs.h"
#include "scenes/PlayedCharacter.h"
#include "thirdparty/imgui/imgui.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace WCH = WorldCoordinates::Hex;

Overlay::Overlay(Parts parts)
    : m_parts(std::move(parts))
{
}

void Overlay::draw()
{
    ImGui::Begin("Scene Properties##IC_Camp");

    ImGui::Text("FPS: %.1f", m_parts.fps);

    if (ImGui::BeginTabBar("MyTabBar"))
    {
        if (ImGui::BeginTabItem("Debug"))
        {
            ImGui::Checkbox("Draw Hex Grid", &m_drawHexGrid);
            ImGui::Checkbox("Draw Debug", &m_drawCollision);
            sf::Vector2i mousePos = m_parts.mouse;
            sf::Vector2f mouseScreen(float(mousePos.x), float(mousePos.y));

            sf::Vector3f worldPos = m_parts.screenToWorld(mousePos);
            sf::Vector2i hexCoords = WCH::worldToHex(worldPos.x, worldPos.z);

            auto& playerTransform = m_parts.entities.getTransform(m_parts.player);
            sf::Vector3f rel = m_parts.home - playerTransform.pos;
            float dist = std::sqrt(rel.x*rel.x + rel.y*rel.y + rel.z*rel.z);

            ImGui::Text("Mouse screen: (%.1f, %.1f)", mouseScreen.x, mouseScreen.y);
            ImGui::Text("World pos: (%.1f, %.1f, %.1f)", worldPos.x, worldPos.y, worldPos.z);
            ImGui::Text("Hex coords: (%d, %d)", hexCoords.x, hexCoords.y);
            ImGui::Text("Distance: %.1f", dist);
            ImGui::Text("Camera Forward: (%.2f, %.2f, %.2f)", 
                m_parts.entities.getTransform(m_parts.camera).forward().x,
                m_parts.entities.getTransform(m_parts.camera).forward().y,
                m_parts.entities.getTransform(m_parts.camera).forward().z
            );
            ImGui::Text("Camera Right: (%.2f, %.2f, %.2f)", 
                m_parts.entities.getTransform(m_parts.camera).right().x,
                m_parts.entities.getTransform(m_parts.camera).right().y,
                m_parts.entities.getTransform(m_parts.camera).right().z
            );
            ImGui::Text("Camera Up: (%.2f, %.2f, %.2f)", 
                m_parts.entities.getTransform(m_parts.camera).up().x,
                m_parts.entities.getTransform(m_parts.camera).up().y,
                m_parts.entities.getTransform(m_parts.camera).up().z
            );
            if (ImGui::Button("Reset Orientation", ImVec2(-1.0f, 0.0f))) // -1.0f spans full width of panel
            {
                m_parts.entities.getTransform(m_parts.player).setRotation(0.0f, 0.0f, 0.0f);
            }
            ImGui::Separator();

            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Character"))
        {
            ImGui::TextUnformatted("V switches between the character and walking on foot");
            const int kinds = Assets::Instance().getOrbFancyUBO().count();
            for (int kind = 0; kind < kinds; ++kind)
            {
                if (m_parts.orbs.fancyMovements()[kind].flight != OrbFlight::None) continue; // Not to be played
                if (kind > 0) ImGui::SameLine();
                if (ImGui::Button(Assets::Instance().getOrbFancyName(kind).c_str())) m_parts.becomeCharacter(kind);
            }

            // Changes last until the game is closed; the defaults are in CharacterControl.h
            CharacterControl::Settings& feel = m_parts.played.m_characterControl.settings;
            ImGui::SliderFloat("Hop Speed", &feel.hopSpeed, 1.0f, 12.0f, "%.1f m/s");
            ImGui::SliderFloat("Running", &feel.runFaster, 1.0f, 2.5f, "x %.2f");
            ImGui::SliderFloat("Crouching", &feel.crouched, 0.1f, 1.0f, "x %.2f");
            ImGui::SliderFloat("Hop Kick", &feel.hopKick, 0.5f, 6.0f, "%.1f m/s");
            ImGui::SliderFloat("Jump Kick", &feel.jumpKick, 2.0f, 12.0f, "%.1f m/s");
            ImGui::SliderFloat("Steering in the Air", &feel.airGrip, 0.0f, 40.0f, "%.0f m/s2");
            ImGui::SliderFloat("Roll Speed", &feel.rollSpeed, 2.0f, 25.0f, "%.1f m/s");
            ImGui::SliderFloat("Roll Push", &feel.rollPush, 1.0f, 25.0f, "%.0f m/s2");
            if (feel.springs)
            {
                ImGui::SliderFloat("Spring off the Cap", &feel.springKick, 2.0f, 15.0f, "%.1f m/s");
                ImGui::SliderFloat("Highest Spring", &feel.springMost, 2.0f, 20.0f, "%.1f m/s");
                ImGui::SliderFloat("Gain at Each Bounce", &feel.springGain, 0.5f, 2.0f, "x %.2f");
            }
            if (feel.glides)
            {
                ImGui::SliderFloat("Leap into the Air", &feel.leapKick, 2.0f, 15.0f, "%.1f m/s");
                ImGui::SliderFloat("Falling on Wings", &feel.glideFall, 0.3f, 8.0f, "%.1f m/s");
                ImGui::SliderFloat("Gliding Speed", &feel.glideSpeed, 2.0f, 25.0f, "%.1f m/s");
                ImGui::SliderFloat("Steering on Wings", &feel.glideGrip, 1.0f, 30.0f, "%.0f m/s2");
            }
            if (feel.walks)
            {
                // The defaults of these are in bin/characters.json
                ImGui::SliderFloat("Grip on the Ground", &feel.walkGrip, 5.0f, 80.0f, "%.0f m/s2");
                ImGui::SliderFloat("Slowing after a Roll", &feel.slowing, 2.0f, 40.0f, "%.0f m/s2");
                ImGui::SliderFloat("Steering in a Roll", &feel.rollSteer, 0.0f, 25.0f, "%.0f m/s2");
                ImGui::SliderFloat("Pull of a Hill", &feel.rollDownhill, 0.0f, 3.0f, "x %.1f");
            }
            ImGui::SliderFloat("Swim Speed", &feel.swimSpeed, 0.5f, 8.0f, "%.1f m/s");
            ImGui::SliderFloat("Dive Speed", &feel.diveSpeed, 0.5f, 8.0f, "%.1f m/s");

            ImGui::SeparatorText("Camera");
            for (int i = 0; i < static_cast<int>(m_parts.played.m_followCamera.styles.size()); ++i)
            {
                if (i > 0) ImGui::SameLine();
                ImGui::RadioButton(m_parts.played.m_followCamera.styles[i].name, &m_parts.played.m_followCamera.style, i);
            }
            // Likewise, with the defaults in FollowCamera.h
            FollowCamera::Style& style = m_parts.played.m_followCamera.styles[m_parts.played.m_followCamera.style];
            ImGui::SliderFloat("Distance", &style.distance, 2.0f, 30.0f, "%.1f m");
            ImGui::SliderAngle("Tilt", &style.pitch, -75.0f, 0.0f);
            ImGui::SliderFloat("Turning", &style.swing, 0.0f, 4.0f, "%.1f rad/s");
            ImGui::SliderFloat("Drift Behind", &m_parts.played.m_followCamera.drift, 0.0f, 2.0f, "%.2f rad/s");
            ImGui::SliderFloat("Zoom", &m_parts.played.m_followCamera.scale, 0.125f, 2.5f, "x %.2f");
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("SSAO Debug"))
        {
            ImGui::Checkbox("Show SSAO Blur", &m_debugShowSSAOBlur);
            ImGui::SliderFloat("SSAO Kernel Radius", &m_parts.ambientOcclusion.m_debugSSAOKernelRadius, 0.1f, 100.0f);
            ImGui::SliderFloat("SSAO Bias", &m_parts.ambientOcclusion.m_debugSSAOBias, 0.0001f, 1.0f);
            ImGui::SliderInt("SSAO Sample Count", &m_parts.ambientOcclusion.m_sampleCount, 1, m_parts.ambientOcclusion.m_ssaoKernelSize);
            ImGui::Separator();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Orb Physics"))
        {
            ImGui::Text("Orbs taking part: %d", static_cast<int>(m_parts.orbs.physics().bodies().size()));
            ImGui::Text("Awake: %d, contacts: %d", m_parts.orbs.physics().awakeCount(), m_parts.orbs.physics().contactCount());
            ImGui::Text("Time per frame: %.2f ms", m_parts.orbs.physicsMs());
            ImGui::SliderFloat("Bounciness", &m_parts.orbs.physics().settings.bounciness, 0.0f, 0.95f);
            ImGui::SliderFloat("Grip", &m_parts.orbs.physics().settings.grip, 0.0f, 1.5f);
            ImGui::SliderFloat("Rolling drag", &m_parts.orbs.physics().settings.rollDrag, 0.0f, 0.5f);
            if (ImGui::Button("Toss orbs within 60 m"))
            {
                const sf::Vector3f& pos = m_parts.entities.getTransform(m_parts.player).pos;
                m_parts.orbs.physics().toss({ pos.x, pos.y, pos.z }, 60.0f, 10.0f);
            }
            if (ImGui::Button("Drop 200 orbs ahead")) m_parts.orbs.dropOrbs(200);

            ImGui::Separator();
            ImGui::Text("Animals ahead");
            ImGui::SliderInt("How many", &m_animalsToDrop, 1, 300);
            constexpr int IN_A_ROW = 5;
            int button = 0;
            for (const Animals::Kind& kind : m_parts.animals.kinds())
            {
                if (button++ % IN_A_ROW != 0) ImGui::SameLine();
                const auto& t = m_parts.entities.getTransform(m_parts.player);
                if (ImGui::Button(kind.name.c_str())) m_parts.animals.drop(kind.name, m_animalsToDrop, { t.pos.x, t.pos.z }, Heading::of(t.orientation()));
            }

            ImGui::Separator();
            int bouncing = 0, rolling = 0, flying = 0, swimming = 0;
            for (const OrbBody& body : m_parts.orbs.physics().bodies())
            {
                const OrbMood mood = m_parts.entities.getOrb(body.owner).trip.mood;
                bouncing += mood == OrbMood::Bouncing;
                rolling  += mood == OrbMood::Rolling;
                flying   += mood == OrbMood::Flying || mood == OrbMood::Landing;
                swimming += mood == OrbMood::Swimming;
            }
            ImGui::Text("On their way: %d bouncing, %d rolling, %d flying, %d swimming", bouncing, rolling, flying, swimming);
            if (ImGui::Button("Call orbs within 100 m")) m_parts.orbs.callOrbs(100.0f);
            if (ImGui::Button("Reload movement settings")) m_parts.orbs.loadOrbMovement();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Eyes"))
        {
            constexpr float DISTANCE = 100.0f;
            if (ImGui::Checkbox("React by themselves", &m_parts.orbs.m_orbsReact)) m_parts.orbs.m_orbsWatchPlayer = false;
            ImGui::TextDisabled("Anything below turns that off");

            if (ImGui::Checkbox("Orbs within 100 m watch me", &m_parts.orbs.m_orbsWatchPlayer))
            {
                m_parts.orbs.m_orbsReact = false;
                m_parts.orbs.forEachEyesWithin(2.0f * Orbs::ORB_PHYSICS_RANGE, [](const OrbBody&, CEyes& eyes) { EyeBehaviour::lookAhead(eyes); });
            }
            if (ImGui::Button("Look at where I am standing"))
            {
                m_parts.orbs.m_orbsReact = m_parts.orbs.m_orbsWatchPlayer = false;
                m_parts.orbs.forEachEyesWithin(DISTANCE, [face = m_parts.playerFace()](const OrbBody&, CEyes& eyes) { EyeBehaviour::lookAt(eyes, face); });
            }
            ImGui::SameLine();
            if (ImGui::Button("Look ahead"))
            {
                m_parts.orbs.m_orbsReact = m_parts.orbs.m_orbsWatchPlayer = false;
                m_parts.orbs.forEachEyesWithin(2.0f * Orbs::ORB_PHYSICS_RANGE, [](const OrbBody&, CEyes& eyes) { EyeBehaviour::lookAhead(eyes); });
            }

            ImGui::Separator();
            static int mood = 0;
            for (int i = 0; i < static_cast<int>(m_parts.orbs.m_eyeBehaviour.expressions.size()); ++i)
            {
                if (i % 4 != 0) ImGui::SameLine();
                if (ImGui::RadioButton(m_parts.orbs.m_eyeBehaviour.expressions[i].name, &mood, i))
                {
                    m_parts.orbs.m_orbsReact = false;
                    m_parts.orbs.forEachEyesWithin(DISTANCE, [](const OrbBody&, CEyes& eyes) { EyeBehaviour::setMood(eyes, static_cast<EyeMood>(mood)); });
                }
            }

            // Changes last until the game is closed; the defaults are in EyeBehaviour.cpp
            EyeExpression& expression = m_parts.orbs.m_eyeBehaviour.expressions[mood];
            ImGui::SliderFloat("Upper lid", &expression.upperLid, -0.25f, 1.0f);
            ImGui::SliderFloat("Lower lid", &expression.lowerLid, 0.0f, 1.0f);
            ImGui::SliderFloat("Slant (degrees)", &expression.slant, -45.0f, 45.0f);
            ImGui::SliderFloat("Pupils", &expression.pupils, -1.0f, 1.0f);
            ImGui::SliderFloat("Blinking", &expression.blinking, 0.0f, 5.0f);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Weather"))
        {
            ImGui::Checkbox("Changes by Itself", &m_parts.weather.changesByItself);
            const std::string_view name = Weather::KINDS[m_parts.weather.kind()].name;
            if (m_parts.weather.isTurning())
                ImGui::Text("Turning into %s, done in %.0f s", name.data(), m_parts.weather.remaining());
            else if (m_parts.weather.changesByItself)
                ImGui::Text("%s, next change in %.0f s", name.data(), m_parts.weather.remaining());
            else
                ImGui::Text("%s", name.data());
            ImGui::SliderFloat("Pace of Changes", &m_parts.weather.pace, 0.2f, 20.0f, "%.1f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);

            constexpr float QUICKLY = 20.0f; // Seconds
            for (int i = 0; i < static_cast<int>(Weather::KINDS.size()); ++i)
            {
                if (i % 3 != 0) ImGui::SameLine();
                if (ImGui::Button(Weather::KINDS[i].name)) m_parts.weather.headFor(i, QUICKLY * m_parts.weather.pace);
            }
            ImGui::Separator();
            ImGui::SliderFloat("Wind Speed", &m_parts.windSpeed, 0.0f, 10.0f);
            float blowsTowards = glm::degrees(std::atan2(m_parts.windDirection.x, -m_parts.windDirection.y));
            if (blowsTowards < 0.0f) blowsTowards += 360.0f;
            if (ImGui::SliderFloat("Blows Towards (degrees)", &blowsTowards, 0.0f, 359.0f, "%.0f"))
            {
                const float angle = glm::radians(blowsTowards);
                m_parts.windDirection = { std::sin(angle), -std::cos(angle) };
            }
            ImGui::SliderFloat("Cloud Cover", &m_parts.cloudCover, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat("Sea Sounds", &m_parts.seaSounds.volume, 0.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::Separator();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Entity Manager"))
        {
            auto& m_entities = m_parts.entities;
            static std::vector<std::string> tags;
            if (tags.size() != m_entities.getEntityMap().size() + 1)
            {
                tags.clear();
                tags.push_back("ALL");
                for (auto& [tag, entities] : m_entities.getEntityMap())
                {
                    tags.push_back(tag);
                }
            }
            static int currentTagIndex = 0;
            static int currentEntityIndex = 0;

            const char* currentTag = tags[currentTagIndex].c_str();
            if (ImGui::BeginCombo("Tags", currentTag))
            {
                for (int n = 0; n < tags.size(); n++)
                {
                    bool isSelected = (currentTagIndex == n);
                    if (ImGui::Selectable(tags[n].c_str(), isSelected))
                    {
                        currentTagIndex = n;
                        currentEntityIndex = 0;
                    }
                    if (isSelected)
                        ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            std::vector<SoAEntityHandle> entities;
            if (tags[currentTagIndex] == "ALL") entities = m_parts.entities.getEntities();
            else entities = m_parts.entities.getEntities(tags[currentTagIndex]);
            if (!entities.empty())
            {
                std::vector<std::string> entityLabels;
                for (auto e : entities)
                {
                    entityLabels.push_back(m_parts.entities.getTag(e) + " " + std::to_string(int(e.index)) + " " + std::to_string(int(1)) + "," + std::to_string(int(0)));
                }
                const char* currentEntity = entityLabels[currentEntityIndex].c_str();
                if (ImGui::BeginCombo("Entities", currentEntity))
                {
                    for (int n = 0; n < entityLabels.size(); n++)
                    {
                        bool isSelected = (currentEntityIndex == n);
                        if (ImGui::Selectable(entityLabels[n].c_str(), isSelected))
                            currentEntityIndex = n;
                        if (isSelected)
                            ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }
                if (!entities.empty())
                {
                    auto entity = entities[currentEntityIndex];
                    ImGui::Text("ID: %d", int(entity.index));
                    ImGui::Text("Tag: %s", m_parts.entities.getTag(entity).c_str());
                    ImGui::Button("Destroy Entity");
                    if (ImGui::IsItemClicked())
                    {
                        if (m_parts.entities.getTag(entity) != "player")
                        {
                            m_parts.entities.destroyEntity(entity);
                            currentEntityIndex = 0;
                        }
                    }
                }
            }
            ImGui::Separator();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Time and Date"))
        {
            bool changed = false;
            float timeOfDayF = static_cast<float>(m_parts.date.timeOfDay);
            if (ImGui::SliderFloat("Time of Day (hours)", &timeOfDayF, 0.0f, 24.0f))
            {
                m_parts.date.timeOfDay = static_cast<double>(timeOfDayF);
                changed = true;
            }
            changed |= ImGui::SliderFloat("Latitude", &m_parts.date.latitude, -90.0f, 90.0f);
            changed |= ImGui::SliderFloat("Longitude", &m_parts.date.longitude, -180.0f, 180.0f);
            changed |= ImGui::InputInt("Year", &m_parts.date.year);
            changed |= ImGui::SliderInt("Month", &m_parts.date.month, 1, 12, "%d", ImGuiSliderFlags_AlwaysClamp);
            const int daysInMonth = Astro::daysInMonth(m_parts.date.month, m_parts.date.year);
            changed |= ImGui::SliderInt("Day", &m_parts.date.day, 1, daysInMonth, "%d", ImGuiSliderFlags_AlwaysClamp);
            m_parts.date.day = std::min(m_parts.date.day, daysInMonth);

            // Eclipse tables give universal time
            const double universalTime = std::fmod(m_parts.date.timeOfDay - m_parts.date.longitude / 15.0 + 48.0, 24.0);
            const int    minutes       = static_cast<int>(universalTime * 60.0);
            ImGui::Text("Universal time: %02d:%02d", minutes / 60, minutes % 60);
            ImGui::Text("Sun uncovered: %.1f%%", m_parts.sky.eclipse.sunVisible * 100.0f);
            if (changed) {
                m_parts.changeDate();
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}
