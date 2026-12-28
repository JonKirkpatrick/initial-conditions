#include <SFML/Graphics.hpp>

#include "core/GameEngine.h"

#include <algorithm>
#include <cstdlib>
#include <omp.h>

/**
 * @brief Leaves some of the processor free for the desktop and other programs.
 *
 * All threads must finish before a frame can go on, so with one on every core, the whole frame waits
 * whenever another program interrupts one of them. OMP_NUM_THREADS still sets another number.
 */
static void limitThreads()
{
    constexpr int MOST = 6; // More hardly make the physics any faster
    if (!std::getenv("OMP_NUM_THREADS")) omp_set_num_threads(std::clamp(omp_get_num_procs() / 2, 1, MOST));
}

int main()
{
    limitThreads();
    GameEngine g("assets.txt");
    g.run();
}
