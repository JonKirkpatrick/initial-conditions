#include "scenes/MadeLandmarks.h"
#include "core/Assets.h"
#include "scenes/PlacedProps.h"

#include <iostream>

MadeLandmarks::MadeLandmarks(PlacedProps& props, const RegionFile& region, LandmarkShelf shelf)
    : m_props(props)
    , m_shelf(std::move(shelf))
    , m_landmarks(landmarksOf(region))
{
    refresh();
}

void MadeLandmarks::refresh()
{
    const auto shelf = m_shelf.all();
    for (const Landmark& landmark : m_landmarks)
    {
        const auto found = shelf.find(landmark.id);
        std::string name; // Another one each time it is made: whatever stands somewhere needs its model as long as the game runs
        if (found != shelf.end())
        {
            std::error_code error;
            const auto made = std::filesystem::last_write_time(found->second / "model.glb", error);
            if (!error) name = landmark.id + " " + std::to_string(made.time_since_epoch().count());
        }
        const auto standing = m_standing.find(landmark.id);
        if (name == (standing == m_standing.end() ? std::string() : standing->second)) continue;

        if (standing != m_standing.end())
        {
            m_props.take(standing->second);
            m_standing.erase(standing);
        }
        if (name.empty()) continue;
        if (!Assets::Instance().getModel(name)) Assets::Instance().learnModel(name, (found->second / "model.glb").string());
        m_standing[landmark.id] = name; // Also if it can't be read, or it would be tried again each time
        PropPlacement place;
        place.position = { landmark.at.x, landmark.at.y };
        place.yaw      = landmark.turned;
        m_props.put(name, place);
    }
}
