/**
 * @file film.cpp
 * @brief Films the shots in film_shots.inc, for tools/film.py to cut together. See tools/README.md.
 *
 * Like photos.cpp it plays a private copy of Scene_IC_Camp.cpp that play.py patches. In that copy every update
 * takes 1/60 s, however long it takes to draw, so a film is smooth even from a computer without a graphics card.
 */

#define frameHook harnessFrameHook
#include "Harness.h"
#undef frameHook
#include "environment/Biplane.h"
#include "environment/Buggy.h"
#include "environment/Walker.h"
#include "environment/Watercraft.h"
#include "environment/Bridge.h"
#include <cstring>
#include <fstream>
#include <functional>
#include <thread>
static const std::string filmSize = getenv("SIZE") ? getenv("SIZE") : "";
const sf::Vector2u testWindow = filmSize == "4K" ? sf::Vector2u{3840, 2160} : filmSize == "QHD" ? sf::Vector2u{2560, 1440} : filmSize == "small" ? sf::Vector2u{640, 360} : sf::Vector2u{1920, 1080};
bool photoHidesHud = true;
bool filmSkip = false; ///< Plays a frame without drawing it.
std::function<void()> photoCamera;
std::vector<Figures::Member> filmFriends; ///< Drawn as well as the one who is played
static FILE* pipeTo = nullptr;
static std::string picture;
static double filmT = 0; ///< Seconds into the shot
void frameHook(GameEngine& e)
{
    while (GLenum error = glGetError()) if (glErrs++ < 5) printf("GL error %x\n", error);
    if (filmSkip || (!pipeTo && picture.empty())) return;
    const auto size = e.m_window.getSize();
    static std::vector<unsigned char> px;
    px.resize(size.x * size.y * 4);
    glReadPixels(0, 0, size.x, size.y, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    if (pipeTo) fwrite(px.data(), 1, px.size(), pipeTo);
    else shot = picture, savePicture(px, size, picture), picture.clear();
}
struct Film : TestGame
{
    void still(int n) { filmSkip = true; run(n); filmSkip = false; }
    /// Seconds in the game, without drawing them
    void wait(float s) { filmSkip = true; for (int i = std::lround(s * 60); i > 0; --i) { run(1); std::this_thread::sleep_for(std::chrono::milliseconds(2)); } filmSkip = false; }
    void settle(float x, float z)
    {
        for (int i = 0; i < 100 && !camp->m_land->isLoaded(x, z); ++i) wait(.1f), std::this_thread::sleep_for(std::chrono::milliseconds(50));
        for (int i = 0; i < 12; ++i) wait(.1f), std::this_thread::sleep_for(std::chrono::milliseconds(150));
    }
    /// Records. With PREVIEW=n only n pictures
    void record(const std::string& name, float seconds, std::function<void(float)> each = {})
    {
        const int frames = std::lround(seconds * 30), previews = getenv("PREVIEW") ? atoi(getenv("PREVIEW")) : 0;
        if (!previews)
        {
            const std::string cmd = "ffmpeg -v error -y -f rawvideo -pix_fmt rgba -s " + std::to_string(testWindow.x) + "x" + std::to_string(testWindow.y)
                + " -r 30 -i - -vf vflip -c:v libx264 -preset veryfast -crf 12 -pix_fmt yuv420p " + "../clips/" + name + ".mp4";
            pipeTo = popen(cmd.c_str(), "w");
            if (!pipeTo) printf("Could not start ffmpeg\n"), exit(1);
        }
        sf::Clock k;
        for (int i = 0; i < frames; ++i)
        {
            filmT = i / 30.;
            if (each) each(filmT);
            still(1);
            const bool draws = !previews || i % std::max(frames / previews, 1) == frames / previews / 2;
            if (previews && draws) picture = "film_" + name + "_" + std::to_string(i / std::max(frames / previews, 1));
            filmSkip = !draws, run(1), filmSkip = false;
        }
        if (pipeTo && pclose(pipeTo) != 0) printf("ffmpeg failed\n"), exit(1);
        pipeTo = nullptr;
        printf("recorded %s, %d frames in %.0f s, GL errors %d\n", name.c_str(), frames, k.getElapsedTime().asSeconds(), glErrs), fflush(stdout);
    }
};
using glm::vec2;
using glm::vec3;

int main(int n, char** a)
{
    Film g;
    auto settle = [&](float x, float z) {
        g.settle(x, z);
    };
#include "staging.inc"
    std::vector<std::pair<std::string, std::function<void()>>> shots;
#include "film_shots.inc"
    bool found = false;
    for (auto& [name, f] : shots) if (n == 2 && name == a[1]) found = true, f();
    if (!found) printf("There is no such shot\n");
    fflush(stdout);
    _exit(!found);
}
