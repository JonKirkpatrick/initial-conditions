/**
 * @file RoadTiles.cpp
 * @brief Reading the roads of a terrain tile: how far away they are, and what is seen of them from afar.
 */

#include "environment/Roads.h"
#include <cmath>
#include <cstdio>
#include <fstream>
using namespace std;

int bad = 0;

void ck(const char* name, bool ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    bad += !ok;
}

int main()
{
    // A paved road along x = 401 m, 7 m wide
    const auto toEdge = [](float x) { return min(abs(x - 401) - 3.5f, Roads::RANGE); };
    const filesystem::path path = filesystem::temp_directory_path() / "road_tile_for_a_test.bin";
    {
        ofstream file(path, ios::binary);
        for (int row = 0; row < Roads::SIDE; row++)
            for (int col = 0; col < Roads::SIDE; col++)
                file.put(char(lround((toEdge(col * Roads::TEXEL) + Roads::RANGE) / (2 * Roads::RANGE) * 255))), file.put(char(255));
    }
    const Roads::Tile tile = Roads::load(path);
    ck("a tile comes with all its levels", tile.size() == Roads::bytesOf());

    float worst = 0;
    for (float x = 0; x <= 1024; x += .37f)
        if (abs(x - 401) > 2) worst = max(worst, abs(Roads::toEdge(tile.data(), x, 1024 - x) - toEdge(x))); // The middle is cut off
    printf("off by %.2f m at most\n", worst);
    ck("it tells how far the road is", worst < .6f);
    ck("the edges of a tile and what lies beyond do no harm", Roads::toEdge(tile.data(), -5, 1030) == Roads::RANGE);

    size_t last = tile.size() - 2 * Roads::sideOf(4) * Roads::sideOf(4);
    const int near = tile[last + 2 * (10 * 32 + 12)], far = tile[last + 2 * (10 * 32 + 25)];
    printf("in the smallest level %d by the road, %d far from it\n", near, far);
    ck("from afar the road is still there", near < far && far == 255);

    {
        ofstream file(path, ios::binary);
        file << "too short";
    }
    ck("a file of another size has no roads", Roads::load(path) == Roads::none());
    filesystem::remove(path);
    ck("nor has a missing one", Roads::load(path) == Roads::none());
    return bad;
}
