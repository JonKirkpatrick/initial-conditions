/**
 * @file ecosim.cpp
 * @brief A trial of an ecosystem on a hex grid, in which critters live by rules such as "eats anything red".
 *
 *     ecosim world.json --seed 1 --years 200 [--shuffled] [--free] [--out history.csv]
 *
 * Nobody decides who is fit: whoever finds food, gets away and finds a mate has young, with a mix of both parents and small changes.
 * Energy only comes from the sun and only leaves as heat. That is counted in whole numbers and has to come out exactly.
 *
 * --shuffled is the control: everybody sees the red of things as that of another of the same kind. Just as much looks red, but being
 * red oneself makes no difference. --free leaves out what it costs to eat everything.
 */

#include "Rule.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>

inline int W = 64, H = 64, CELLS = W * H; ///< Set by the laws, always powers of two
constexpr int YEAR = 240, DAY = 8;       ///< Steps
constexpr int CAP = 6000;                ///< The most a patch of plants can hold
constexpr int KINDS = 3;                 ///< Grass, berries, cubecaps
constexpr int BODY = 20;                 ///< Energy in the body, for each thousandth of size
constexpr int PLANT_MINERALS[KINDS]{ 20, 40, 100 }; ///< What they need to grow, in thousandths of their energy
constexpr const char* PLANTS[KINDS]{ "grass", "berries", "cubecaps" };

/// What things are made of. Poison feeds nobody; for a gut, its place stands for how much of it that gut can clear.
enum Substance { Fibre, Sugar, Meat, Shell, Poison, SUBSTANCES };
constexpr std::array<const char*, SUBSTANCES> SUBSTANCE_NAMES{ "fibre", "sugar", "meat", "shell", "poison" };
using Substances = std::array<int, SUBSTANCES>; ///< In thousandths.

/// The body, and with a gut also how poisonous it is and how much of the gut is for each substance
enum Gene { GRed, GGreen, GBlue, GSize, GSpeed, GTall, GPointed, GSquare, BODY_GENES, GPoison = BODY_GENES, GGut, GENES = GGut + SUBSTANCES };
constexpr std::array<const char*, GENES> GENE_NAMES{ "red", "green", "blue", "size", "speed", "tall", "pointed", "square", "poison", "gutFibre", "gutSugar", "gutMeat", "gutShell", "gutPoison" };
constexpr std::array<const char*, 5> SOURCES{ "grass", "berries", "cubecaps", "carcasses", "critters" };
using Genes = std::array<int, GENES>;
enum Drive { Eats, Fears, Likes, DRIVES };
constexpr const char* DRIVE_NAMES[DRIVES]{ "eats", "fears", "likes" };

struct Patch { int64_t energy = 0; int red = 0, green = 0, blue = 0, pointed = 0, seenRed = 0, poison = 0; int64_t mineral = 0; int coat = 0, spreads = 0; };
struct Cell { int64_t soil = 0, carcassMineral = 0; int carcassPoison = 0, carcassShell = 0;
              int wet = 0; std::array<int, KINDS> suits{}; ///< How well each kind of plant does here, in thousandths
              bool house = false, sheltered = false; Patch plants[KINDS]; int64_t carcass = 0, litter = 0; int carcassSize = 0, first = -1; };

struct Animal
{
    int                      line = 0, cell = 0, age = 0, generation = 0, next = -1, seenRed = 0, stomach = 0, breadth = 0; ///< Breadth: how many kinds of things it eats, in thousandths
    int64_t                  fat = 0, load = 0, mineral = 0; ///< Load: what is in the stomach and was no good
    Genes                    genes{};
    std::array<Rule, DRIVES> rules;
    int                      seedKind = -1;
    Patch                    seed;
    std::vector<std::pair<int64_t, Patch>> seeds; ///< With the meal: after how much has passed each comes out
    int64_t                  passed = 0;
    bool                     moved = false, alive = true;
    std::string              why;

    int64_t mostFat() const { return 60 * genes[GSize]; }
    int64_t body() const { return BODY * genes[GSize]; }
    int64_t stomachHolds() const { return 40 * genes[GSize]; }
    int     sight() const { return 2 + genes[GTall] / 400; }
};

/// What the world is like, from the file
struct Laws
{
    int sun = 130;     ///< What a patch can catch in a step of high summer
    int catches = 450; ///< How often a hunter catches its equal, in thousandths
    int hides = 0;     ///< How much of that lush plants take away from a hunter
    int hunts = 900;   ///< How full a hunter still hunts
    int leaves = 0;    ///< What of a plant is out of reach, so that it grows again

    int strays = 0;    ///< How many come in from the next valley each season, while there are fewer than 30 of a kind

    int small = 0;     ///< What a tiny body loses in heat for being tiny. One of middling size loses about half of that
    int places = 0;    ///< How much each kind of plant keeps to its own places, in thousandths
    int gut = 0;       ///< 0: only how many kinds it eats counts. 1: a gut, where half the enzyme gives a quarter of the food. 2: half gives half. 3: as 1, with room for everything
    int yields = 800;  ///< What a gut that is all for one substance gets out of it
    int alone = 60;    ///< One in how many steps a bush of berries spreads by itself
    int withers = 0;   ///< One in how many steps a bush dies of age, and leaves room. With this, what ate its berries carries the seeds until there is room for them
    int land = 64;     ///< How many hexes wide and high it is: 32, 64, 128 or 256
    int seeds = 0;     ///< 1: seeds of berries come out with the meal they came in with, or where their carrier dies, and grow if there is room
    int coats = 0;     ///< 1: how tough the coat of a seed is, and how much a bush spreads by itself, change from bush to bush. Needs seeds
    int soil = 0;      ///< Whether plants need minerals, which only come back with what dies and what is left
    int diets = 12;    ///< One in how many young has a changed diet. For what they fear and like it is one in 12

    static Laws read(const nlohmann::json& j)
    {
        Laws l;
        for (const auto& [name, value] : { std::pair{ "sun", &l.sun }, std::pair{ "catches", &l.catches }, std::pair{ "hides", &l.hides }, std::pair{ "hunts", &l.hunts }, std::pair{ "leaves", &l.leaves }, std::pair{ "strays", &l.strays }, std::pair{ "small", &l.small }, std::pair{ "places", &l.places }, std::pair{ "diets", &l.diets }, std::pair{ "gut", &l.gut }, std::pair{ "soil", &l.soil }, std::pair{ "yields", &l.yields }, std::pair{ "alone", &l.alone }, std::pair{ "withers", &l.withers }, std::pair{ "land", &l.land }, std::pair{ "seeds", &l.seeds }, std::pair{ "coats", &l.coats } })
            if (j.contains(name)) *value = j[name];
        for (const auto& [name, value] : j.items())
            if (!value.is_number_integer() || std::string(" sun catches hides hunts leaves strays small places diets gut soil yields alone withers land seeds coats ").find(" " + name + " ") == std::string::npos)
                throw std::runtime_error("PROBLEM laws: " + name + " is not one of them, or not a whole number");
        if (l.diets < 1 || l.alone < 1 || l.withers < 0) throw std::runtime_error("PROBLEM laws: diets and alone have to be at least 1, and withers 0");
        if (l.land != 32 && l.land != 64 && l.land != 128 && l.land != 256) throw std::runtime_error("PROBLEM laws: land has to be 32, 64, 128 or 256");
        if (l.coats && (!l.seeds || !l.gut)) throw std::runtime_error("PROBLEM laws: coats needs seeds and a gut");
        W = H = l.land, CELLS = W * H;
        return l;
    }
};

struct Line { std::string name; int count = 0; bool kept = false; ///< Never changes, and there are always about as many
              Genes genes{}; std::array<Rule, DRIVES> rules; };

struct Thing { enum What { Plant, Carcass, Other, House } what; int index; int64_t energy; Traits traits; };

class World
{
public:
    Laws                m_laws;
    std::vector<Line>   m_lines;
    std::vector<Animal> m_animals;
    std::vector<Cell>   m_cells = std::vector<Cell>(size_t(CELLS)); // After the laws, which say how many
    Random              m_random;
    bool                m_shuffled, m_free, m_tells = false;
    std::array<std::array<int64_t, SOURCES.size()>, 8> m_ate{}; ///< For each line, what fed it this year
    int64_t             m_minerals = 0; ///< All there are
    int64_t             m_sun = 0, m_heat = 0, m_start = 0;
    int64_t             m_carried = 0, m_own = 0; ///< New bushes this year, from a seed that somebody ate and from a bush itself
    std::array<std::array<int64_t, 2>, 8> m_winter{}; ///< For each line: how fat it is when the frost begins, in thousandths, and the fewest there were this year
    int                 m_step = 0, m_strays = 0;
    std::array<std::array<int, 5>, 8> m_deaths{}; ///< For each line: hunger, age, eaten, frost, poison
    std::vector<std::array<int, 3>>   m_offsets;  ///< q, r and how far, nearest first
    static constexpr int EACH = 16;
    std::array<std::vector<Traits>, KINDS + 1 + 8> m_catalogue;

    World(const nlohmann::json& world, uint64_t seed, bool shuffled, bool free) : m_laws(Laws::read(world.at("laws"))), m_random{ seed * 7919 + 17 }, m_shuffled(shuffled), m_free(free)
    {
        const nlohmann::json& critters = world.at("critters");
        for (int q = -4; q <= 4; ++q) for (int r = -4; r <= 4; ++r)
            if (const int d = (std::abs(q) + std::abs(r) + std::abs(q + r)) / 2; d <= 4) m_offsets.push_back({ q, r, d });
        std::ranges::stable_sort(m_offsets, {}, [](const auto& o) { return o[2]; });
        for (size_t i = 0; i < critters.size(); ++i) m_lines.push_back(readLine(critters[i], "critters[" + std::to_string(i) + "]"));
        if (m_lines.empty() || m_lines.size() > m_deaths.size()) throw std::runtime_error("PROBLEM critters: needs 1 to 8 of them");
        makeLand();
        lookAround();
        for (size_t l = 0; l < m_lines.size(); ++l)
        {
            for (int i = 0; i < m_lines[l].count * CELLS / 4096; ++i) arrive(int(l));
        }
        // The control starts with a red that says nothing about one's own, too
        for (Animal& a : m_animals) if (const Animal& b = m_animals[m_random.below(int(m_animals.size()))]; b.line == a.line) a.seenRed = b.genes[GRed];
        link();
        m_start = stored();
        m_minerals = minerals();
    }

    int genes() const { return m_laws.gut ? int(GENES) : int(BODY_GENES); }

    void arrive(int l)
    {
        const Line& line = m_lines[l];
        Animal      a;
        a.line = l, a.cell = m_random.below(CELLS), a.genes = line.genes, a.rules = line.rules, a.age = m_random.below(150);
        for (int g = 0; g < genes(); ++g) a.genes[g] = std::clamp(a.genes[g] + m_random.around(80), g == GSize ? 60 : 0, 1000);
        if (m_laws.soil) a.mineral = mineralsOf(a), m_minerals += a.mineral;
        a.seenRed = a.genes[GRed], a.fat = a.mostFat() / 2, a.stomach = stomach(a);
        m_animals.push_back(a);
    }

    static Line readLine(const nlohmann::json& j, const std::string& where)
    {
        Line l;
        for (const char* key : { "name", "count", "body", "eats", "fears", "likes" })
            if (!j.contains(key)) throw std::runtime_error("PROBLEM " + where + ": needs " + key);
        l.name = j["name"], l.count = j["count"], l.kept = j.value("kept", false);
        for (int g = 0; g < BODY_GENES; ++g)
        {
            const auto& body = j["body"];
            if (!body.contains(GENE_NAMES[g]) || !body[GENE_NAMES[g]].is_number_integer() || body[GENE_NAMES[g]] < 0 || body[GENE_NAMES[g]] > 100)
                throw std::runtime_error("PROBLEM " + where + ".body: needs " + GENE_NAMES[g] + ", from 0 to 100");
            l.genes[g] = int(body[GENE_NAMES[g]]) * 10;
        }
        l.genes[GPoison] = j["body"].value("poison", 5) * 10;
        for (int s = 0, all = 0; s < SUBSTANCES; ++s)
        {
            if (!j.contains("gut") || !j["gut"].contains(SUBSTANCE_NAMES[s]) || !j["gut"][SUBSTANCE_NAMES[s]].is_number_integer() || j["gut"][SUBSTANCE_NAMES[s]] < 0)
                throw std::runtime_error("PROBLEM " + where + ".gut: needs " + SUBSTANCE_NAMES[s] + ", from 0 to 100");
            l.genes[GGut + s] = int(j["gut"][SUBSTANCE_NAMES[s]]) * 10, all += l.genes[GGut + s];
            if (all > 1000) throw std::runtime_error("PROBLEM " + where + ".gut: there is only room for 100 in all");
        }
        for (int d = 0; d < DRIVES; ++d) l.rules[d] = Rule::read(j[DRIVE_NAMES[d]], where + "." + DRIVE_NAMES[d]);
        return l;
    }

    // ---- The land ----

    int neighbour(int cell, int q, int r) const { return ((cell / W + r) & (H - 1)) * W + ((cell + q) & (W - 1)); }

    void makeLand()
    {
        const auto hills = [&](int passes) {
            std::vector<int> all(CELLS), next(CELLS);
            for (int& w : all) w = m_random.below(1001) * 100;
            for (int pass = 0; pass < passes; ++pass) // Smoother each time, then stretched again
            {
                for (int c = 0; c < CELLS; ++c) { int sum = 0; for (int i = 0; i < 7; ++i) sum += all[neighbour(c, m_offsets[i][0], m_offsets[i][1])]; next[c] = sum / 7; }
                all.swap(next);
            }
            const auto [low, high] = std::ranges::minmax(all);
            for (int& w : all) w = int(int64_t(w - low) * 1000 / std::max(high - low, 1));
            return all;
        };
        const std::vector<int> wet = hills(m_laws.places ? 20 : 6), stony = hills(20); // Large places have room for a whole people
        std::vector<int> sorted = wet;
        std::ranges::sort(sorted);
        std::vector<int> sortedStony = stony;
        std::ranges::sort(sortedStony);
        const int isStony = m_laws.land == 64 ? 560 : sortedStony[CELLS * 66 / 100]; // As much of it as on a small land, where the highest hill is lower
        for (int c = 0; c < CELLS; ++c)
        {
            Cell& cell = m_cells[c];
            cell.wet = wet[c];
            // Berries on the wettest third, cubecaps where it is stony, grass on the rest
            const int own = stony[c] > isStony ? 2 : wet[c] > sorted[CELLS * 55 / 100] ? 1 : 0;
            for (int k = 0; k < KINDS; ++k) cell.suits[k] = k == own ? 1000 : 1000 - m_laws.places;
        }
        for (int village = 0; village < std::max(7 * CELLS / 4096, 1); ++village)
        {
            const int middle = m_random.below(CELLS);
            for (const auto& [q, r, d] : m_offsets) if (d <= 3 && m_random.oneIn(4)) m_cells[neighbour(middle, q, r)].house = true;
        }
        for (int c = 0; c < CELLS; ++c)
        {
            Cell& cell = m_cells[c];
            for (int i = 0; i < 7; ++i) cell.sheltered |= m_cells[neighbour(c, m_offsets[i][0], m_offsets[i][1])].house;
            const auto grow = [&](int kind, int red, int green, int blue) {
                Patch& p = cell.plants[kind];
                p = { CAP / 2, std::clamp(red + m_random.around(100), 0, 1000), std::clamp(green + m_random.around(100), 0, 1000), std::clamp(blue + m_random.around(100), 0, 1000), m_random.below(100), 0 };
                p.seenRed = std::clamp(red + m_random.around(100), 0, 1000);
                if (m_laws.gut) p.poison = m_random.below(100);
                if (m_laws.coats && kind == 1) p.coat = 100 + m_random.around(100), p.spreads = 200 + m_random.around(100);
                if (m_laws.soil) p.mineral = p.energy * PLANT_MINERALS[kind] / 1000;
            };
            if (!cell.house) grow(0, 250, 700, 200);
            if (!cell.house && cell.wet > 450 && m_random.oneIn(2)) grow(1, 600, 450, 200);
            if (m_laws.soil) cell.soil = 150;
            if (cell.sheltered || (m_laws.places && cell.suits[2] == 1000)) grow(2, 400, 350, 400);
        }
    }

    // ---- What there is to see ----

    int summer() const { const int t = m_step % YEAR; return t < YEAR / 2 ? t * 1000 / (YEAR / 2) : (YEAR - t) * 1000 / (YEAR / 2); } ///< 0 in the middle of winter
    int autumn() const { const int t = std::abs(m_step % YEAR - YEAR * 3 / 4); return std::max(0, 1000 - t * 1000 / (YEAR / 8)); }
    int dark() const { return std::abs(m_step % DAY - DAY / 2) * 1000 / (DAY / 2); }

    Traits plantTraits(const Cell& cell, int kind) const
    {
        const Patch& p = cell.plants[kind];
        Traits       t{};
        const int    turned = kind == 1 ? autumn() * 4 / 10 : 0; // Only the leaves of the berries turn
        t[Red] = std::min(1000, (m_shuffled ? p.seenRed : p.red) + turned), t[Green] = std::max(0, p.green - turned), t[Blue] = p.blue;
        t[Bright] = (t[Red] + t[Green] + t[Blue]) / 3, t[Size] = 20 + int(p.energy * 100 / CAP), t[Wet] = cell.wet, t[Pointed] = p.pointed;
        t[Square] = kind == 2 ? 850 : 0, t[Tall] = kind == 1 ? 250 : 60;
        return t;
    }
    Traits animalTraits(const Animal& a) const
    {
        Traits t{};
        t[Red] = m_shuffled ? a.seenRed : a.genes[GRed], t[Green] = a.genes[GGreen], t[Blue] = a.genes[GBlue], t[Bright] = (t[Red] + t[Green] + t[Blue]) / 3;
        t[Size] = a.genes[GSize], t[Speed] = a.genes[GSpeed], t[Warm] = 400 + a.genes[GSpeed] / 2, t[Wet] = m_cells[a.cell].wet / 2;
        t[Loud] = a.genes[GSize] / 2 + (a.moved ? a.genes[GSpeed] / 2 : 0), t[Pointed] = a.genes[GPointed], t[Square] = a.genes[GSquare], t[Tall] = a.genes[GTall];
        return t;
    }
    void addNow(Traits& t, const Animal& me) const { t[Dark] = dark(), t[Hungry] = 1000 - int(me.fat * 1000 / me.mostFat()), t[Cold] = 1000 - summer(); }

    /// Calls `with` for everything in a cell, until it returns true.
    template <typename With> bool things(int c, int except, With with) const
    {
        const Cell& cell = m_cells[c];
        for (int k = 0; k < KINDS; ++k) if (cell.plants[k].energy > 400 + m_laws.leaves && with(Thing{ Thing::Plant, k, cell.plants[k].energy, plantTraits(cell, k) })) return true;
        if (cell.carcass > 200)
        {
            Traits t{};
            t[Red] = 700, t[Green] = 200, t[Blue] = 200, t[Bright] = 366, t[Size] = cell.carcassSize, t[Wet] = cell.wet, t[Warm] = 200;
            if (with(Thing{ Thing::Carcass, 0, cell.carcass, t })) return true;
        }
        for (int i = cell.first; i >= 0; i = m_animals[i].next)
            if (i != except && m_animals[i].alive && with(Thing{ Thing::Other, i, m_animals[i].fat + m_animals[i].body(), animalTraits(m_animals[i]) })) return true;
        if (cell.house)
        {
            Traits t{};
            t[Red] = 500, t[Green] = 400, t[Blue] = 350, t[Bright] = 416, t[Size] = 1000, t[Warm] = 300, t[Square] = 1000, t[Tall] = 1000;
            if (with(Thing{ Thing::House, 0, 0, t })) return true;
        }
        return false;
    }

    /// A few of each kind that lives now, to tell how picky a diet is
    void lookAround()
    {
        for (auto& kind : m_catalogue) kind.clear();
        for (int tries = 0; tries < 1500; ++tries)
            things(m_random.below(CELLS), -1, [&](const Thing& t) {
                if (t.what == Thing::House) return false;
                auto& kind = m_catalogue[t.what == Thing::Plant ? t.index : t.what == Thing::Carcass ? KINDS : KINDS + 1 + m_animals[t.index].line];
                if (kind.size() < EACH) kind.push_back(t.traits);
                return false;
            });
    }

    /// How much of its food it can use, in thousandths. No stomach is good at everything: the more kinds of things, the less of each.
    int stomach(Animal& a) const
    {
        const Traits me = animalTraits(a);
        int          share = 0;
        for (const auto& kind : m_catalogue)
        {
            int eats = 0, n = 0;
            for (Traits t : kind) // At all hours, hungry or not: "anything, when I am starving" is a wide diet too
                t[Dark] = n * 1000 / EACH, t[Hungry] = n * 7 % EACH * 1000 / EACH, t[Cold] = n * 11 % EACH * 1000 / EACH, ++n, eats += a.rules[Eats].fits(t, me);
            if (n) share += eats * 1000 / n;
        }
        a.breadth = share;
        if (m_laws.gut) return 1000; // What it gets depends on the food
        return m_free ? 670 : std::max(200, 800 - share * 130 / 1000);
    }

    // ---- Substances ----

    /// What a thing is made of, for those who eat it
    Substances madeOf(const Thing& t, const Cell& cell) const
    {
        Substances s{};
        int        poison = 0;
        if (t.what == Thing::Plant)
        {
            constexpr Substances KIND[KINDS]{ { 800, 150, 0, 50, 0 }, { 300, 650, 0, 50, 0 }, { 150, 0, 250, 600, 0 } };
            s = KIND[t.index], poison = cell.plants[t.index].poison;
            if (const int coat = cell.plants[t.index].coat / 2) { for (int i = 0; i < Poison; ++i) s[i] = s[i] * (1000 - coat) / 1000; s[Shell] += coat; } // A coat is shell like any other
        }
        else if (t.what == Thing::Carcass) s[Shell] = cell.carcassShell, poison = cell.carcassPoison;
        else { const Genes& g = m_animals[t.index].genes; s[Shell] = shellOf(g), poison = g[GPoison]; }
        if (t.what != Thing::Plant) s[Meat] = 1000 - s[Shell];
        poison = poison * 3 / 10;
        for (int i = 0; i < Poison; ++i) s[i] = s[i] * (1000 - poison) / 1000;
        s[Poison] = poison;
        return s;
    }
    static int shellOf(const Genes& g) { return (g[GPointed] + g[GSquare]) * 3 / 10; }

    /// The share of the gut that each substance gets. More than there is room for makes all of them less.
    Substances gutOf(const Genes& g) const
    {
        int all = 0;
        for (int s = 0; s < SUBSTANCES; ++s) all += g[GGut + s];
        Substances gut{};
        for (int s = 0; s < SUBSTANCES; ++s) gut[s] = m_laws.gut == 3 ? g[GGut + s] : g[GGut + s] * 1000 / std::max(all, 1000);
        return gut;
    }

    /// Minerals in a body. Shell is mostly that.
    static int64_t mineralsOf(const Animal& a) { return a.body() * (20 + shellOf(a.genes) / 5) / 1000; }
    int64_t minerals() const
    {
        int64_t sum = 0;
        for (const Cell& c : m_cells) { sum += c.soil + c.carcassMineral; for (const Patch& p : c.plants) sum += p.mineral; }
        for (const Animal& a : m_animals) if (a.alive) sum += a.mineral;
        return sum;
    }

    std::string nameOf(const Thing& t) const { return t.what == Thing::Plant ? PLANTS[t.index] : t.what == Thing::Carcass ? "a carcass" : t.what == Thing::House ? "a house" : "a " + m_lines[m_animals[t.index].line].name; }

    // ---- Living ----

    /// How poisonous plants and critters are on average, those that look red and those that don't, in thousandths. Red as a warning would show here.
    std::string warnings() const
    {
        int64_t sums[2][2]{}, n[2][2]{};
        for (const Cell& c : m_cells) for (int k = 0; k < KINDS; ++k) if (c.plants[k].energy > 400 + m_laws.leaves) { const bool red = c.plants[k].red > 500; sums[0][red] += c.plants[k].poison, ++n[0][red]; }
        for (const Animal& a : m_animals) if (a.alive) { const bool red = a.genes[GRed] > 500; sums[1][red] += a.genes[GPoison], ++n[1][red]; }
        std::string s;
        for (int w = 0; w < 2; ++w) for (int red = 1; red >= 0; --red) s += std::string(w ? " critters" : " plants") + (red ? " red " : " other ") + (n[w][red] ? std::to_string(sums[w][red] / n[w][red]) : "none");
        return s;
    }

    int64_t stored() const
    {
        int64_t sum = 0;
        for (const Cell& c : m_cells) { sum += c.carcass + c.litter; for (const Patch& p : c.plants) sum += p.energy; }
        for (const Animal& a : m_animals) if (a.alive) sum += a.fat + a.body() + a.load;
        return sum;
    }
    bool balances() const { return m_start + m_sun - m_heat == stored() && m_minerals == minerals(); }

    void link()
    {
        for (Cell& c : m_cells) c.first = -1;
        for (int i = int(m_animals.size()) - 1; i >= 0; --i) if (m_animals[i].alive) m_animals[i].next = m_cells[m_animals[i].cell].first, m_cells[m_animals[i].cell].first = i;
    }
    void move(int i, int to)
    {
        Animal& a = m_animals[i];
        if (to == a.cell) return;
        int* at = &m_cells[a.cell].first;
        while (*at != i) at = &m_animals[*at].next;
        *at = a.next, a.cell = to, a.next = m_cells[to].first, m_cells[to].first = i, a.moved = true;
        spend(a, 4 + int64_t(a.genes[GSize]) * (300 + a.genes[GSpeed]) / 9000);
        if (a.alive && a.seedKind == 1 && m_laws.seeds) return; // Those come out with the meal
        if (a.alive && a.seedKind == 1 && m_laws.withers)
        {
            Patch& p = m_cells[to].plants[1];
            if (p.energy || m_cells[to].house || a.fat <= 200 || !m_random.oneIn(4)) return; // It carries them on
            a.fat -= 150, p = a.seed, p.energy = 150, p.mineral = 0, a.seedKind = -1, ++m_carried;
        }
        else if (a.alive && a.seedKind >= 0 && m_random.oneIn(12)) // What it ate grows where it goes
        {
            Patch& p = m_cells[to].plants[a.seedKind];
            if (!p.energy && !m_cells[to].house && a.fat > 200) { a.fat -= 150, p = a.seed, p.energy = 150, p.mineral = 0; }
            a.seedKind = -1;
        }
    }
    void spend(Animal& a, int64_t cost, int why = 0)
    {
        const int64_t paid = std::min(cost, a.fat);
        a.fat -= paid, m_heat += paid;
        if (paid < cost) die(a, why);
    }
    /// A seed grows if there is room, and lives off what it lies in
    void drop(const Patch& seed, Cell& cell)
    {
        Patch& p = cell.plants[1];
        const int64_t food = std::min<int64_t>(cell.litter, 150);
        if (p.energy || cell.house || !food) return;
        p = seed, p.energy = food, p.mineral = 0, cell.litter -= food, ++m_carried;
    }
    void die(Animal& a, int why)
    {
        if (!a.alive) return;
        Cell& c = m_cells[a.cell];
        a.alive = false, c.carcass += a.fat + a.body(), c.carcassSize = a.genes[GSize], a.fat = 0;
        c.carcassShell = shellOf(a.genes), c.carcassPoison = a.genes[GPoison], c.carcassMineral += a.mineral, a.mineral = 0;
        c.litter += a.load, a.load = 0;
        for (const auto& [when, seed] : a.seeds) drop(seed, c);
        a.seeds.clear();
        m_deaths[a.line][why]++;
    }

    void step()
    {
        ++m_step;
        growPlants();
        if (m_step % (YEAR / 4) == 0) lookAround();
        const int before = int(m_animals.size());
        for (int i = 0; i < before; ++i) if (m_animals[i].alive) live(i);
        if (m_laws.strays && m_step % (YEAR / 4) == 0)
            for (size_t l = 0; l < m_lines.size(); ++l)
                if (std::ranges::count_if(m_animals, [&](const Animal& a) { return a.alive && a.line == int(l); }) < 30)
                    for (int i = 0; i < m_laws.strays; ++i) { arrive(int(l)); m_sun += m_animals.back().fat + m_animals.back().body(), m_strays++; } // They bring their energy along
        for (size_t l = 0; l < m_lines.size() && m_step % 10 == 0; ++l)
            if (m_lines[l].kept)
                for (auto n = std::ranges::count_if(m_animals, [&](const Animal& a) { return a.alive && a.line == int(l); }); n < m_lines[l].count; ++n) { arrive(int(l)); m_sun += m_animals.back().fat + m_animals.back().body(); }
        std::erase_if(m_animals, [](const Animal& a) { return !a.alive; });
        const int day = m_step % YEAR;
        for (size_t l = 0; l < m_lines.size(); ++l)
        {
            if (day != YEAR * 7 / 8 && day % 10 != 1) continue;
            int64_t n = 0, fat = 0;
            for (const Animal& a : m_animals) if (a.line == int(l)) ++n, fat += a.fat * 1000 / a.mostFat();
            if (day == YEAR * 7 / 8) m_winter[l][0] = fat / std::max<int64_t>(n, 1);
            m_winter[l][1] = day == 1 ? n : std::min(m_winter[l][1], n);
        }
        link();
    }

    void growPlants()
    {
        const int light = m_laws.sun * (150 + summer() * 85 / 100) / 1000;
        for (int c = 0; c < CELLS; ++c)
        {
            Cell& cell = m_cells[c];
            if (cell.carcass) { const int64_t rots = std::min(cell.carcass, cell.carcass / 30 + 5); cell.carcass -= rots, cell.litter += rots; }
            if (cell.carcassMineral) { const int64_t rots = cell.carcassMineral / 30 + 1; cell.carcassMineral -= rots, cell.soil += rots; }
            if (cell.soil > 60) { const int64_t runs = cell.soil / 40; cell.soil -= runs, m_cells[neighbour(c, m_offsets[1 + m_step % 6][0], m_offsets[1 + m_step % 6][1])].soil += runs; } // With the rain
            if (cell.litter) { const int64_t gone = std::min(cell.litter, cell.litter / 50 + 1); cell.litter -= gone, m_heat += gone; }
            for (int k = 0; k < KINDS; ++k)
            {
                Patch& p = cell.plants[k];
                if (!p.energy) continue;
                // Green catches the light, and thorns have to be grown
                int64_t gain = int64_t(light) * (400 + 6 * p.green / 10 - p.pointed / 3 - p.poison / 4 - p.coat / 4 - p.spreads / 4) / 1000 * (CAP + CAP / 6 - p.energy) / CAP;
                if (k == 1 && !m_laws.places) gain = gain * (300 + cell.wet) / 1000;
                gain = gain * cell.suits[k] / 1000;
                gain = std::max<int64_t>(gain, 0);
                if (k == 2)
                {
                    const int64_t from = std::min<int64_t>(cell.litter, 90 * (CAP - p.energy) / CAP); // They live on what is left over
                    if (!cell.sheltered && (!m_laws.places || cell.suits[k] < 1000)) gain = 0;
                    cell.litter -= from, p.energy += from;
                }
                gain = std::min(gain, std::max<int64_t>(CAP - p.energy, 0));
                if (m_laws.soil) // It grows as far as its roots find minerals
                {
                    const int64_t wants = std::max<int64_t>((p.energy + gain) * PLANT_MINERALS[k] / 1000 - p.mineral, 0), gets = std::min(wants, cell.soil);
                    cell.soil -= gets, p.mineral += gets;
                    if (gets < wants) gain = std::clamp<int64_t>(p.mineral * 1000 / PLANT_MINERALS[k] - p.energy, 0, gain);
                }
                p.energy += gain, m_sun += gain;
                const int64_t lives = std::min<int64_t>(p.energy, 3 + p.energy / 400);
                p.energy -= lives, m_heat += lives;
                if (!p.energy) cell.soil += p.mineral, p.mineral = 0;
                if (k == 1 && m_laws.withers && m_random.oneIn(m_laws.withers)) { cell.litter += p.energy, cell.soil += p.mineral, p = {}; continue; }
                if (p.energy > CAP / 3 && (k == 1 && m_laws.coats ? m_random.below(60000) < p.spreads : m_random.oneIn(k == 1 ? m_laws.alone : 60))) sow(c, k);
            }
        }
    }
    void sow(int from, int kind)
    {
        Patch&    parent = m_cells[from].plants[kind];
        const int to = neighbour(from, m_offsets[1 + m_random.below(6)][0], 0), other = neighbour(to, 0, m_offsets[1 + m_random.below(6)][1]);
        Cell&     cell = m_cells[other];
        Patch&    p = cell.plants[kind];
        if (cell.house || p.energy > CAP / 6) return;
        m_heat += p.energy, cell.soil += p.mineral; // Whatever was left there makes way
        p = mutated(parent, kind);
        p.energy = 300, p.mineral = 0, parent.energy -= 300;
        m_own += kind == 1;
    }
    Patch mutated(const Patch& from, int kind)
    {
        Patch p = from;
        for (int* g : { &p.red, &p.green, &p.blue, &p.pointed }) if (m_random.oneIn(4)) *g = std::clamp(*g + m_random.around(80), 0, 1000);
        if (m_laws.gut && m_random.oneIn(4)) p.poison = std::clamp(p.poison + m_random.around(80), 0, 1000);
        if (m_laws.coats && kind == 1) for (int* g : { &p.coat, &p.spreads }) if (m_random.oneIn(4)) *g = std::clamp(*g + m_random.around(80), 0, 1000);
        p.seenRed = p.red;
        for (int i = 0; i < 12; ++i) if (const Patch& o = m_cells[m_random.below(CELLS)].plants[kind]; o.energy) { p.seenRed = o.red; break; }
        return p;
    }

    void live(int i)
    {
        Animal* a = &m_animals[i];
        a->moved = false;
        const Genes& g = a->genes;
        int64_t cost = 12 + g[GSize] / 5 + g[GTall] / 40 + g[GPointed] / 40 + g[GSquare] / 40 + g[GSpeed] / 50;
        cost += m_laws.small * 200 / (g[GSize] + 140);
        for (const Rule& r : a->rules) cost += 2 * r.terms(); // Thinking is not free either
        if (m_laws.gut)
        {
            int all = 0;
            for (int s = 0; s < SUBSTANCES; ++s) all += g[GGut + s];
            cost += std::min(all, 1000) / 100 + g[GPoison] / 40;
            const int64_t passes = std::min<int64_t>(a->load, 2 * g[GSize]);
            a->load -= passes, a->passed += passes, m_cells[a->cell].litter += passes;
            while (!a->seeds.empty() && a->seeds.front().first <= a->passed) { drop(a->seeds.front().second, m_cells[a->cell]); a->seeds.erase(a->seeds.begin()); }
        }
        const bool frost = summer() < 250 && !m_cells[a->cell].sheltered;
        if (frost) cost += 25;
        spend(*a, cost, frost ? 3 : 0);
        if (++a->age > 350 + g[GSize] / 2) die(*a, 1);
        if (!a->alive) return;

        const int    hops = 1 + (m_random.below(1000) < g[GSpeed]);
        const Traits me = animalTraits(*a);
        const int    sight = a->sight();
        const auto   see = [&](int far, const auto& with) {
            for (const auto& [q, r, d] : m_offsets)
            {
                if (d > far) return false;
                const int c = neighbour(m_animals[i].cell, q, r);
                if (things(c, i, [&](Thing t) { addNow(t.traits, m_animals[i]); return with(t, c, q, r, d); })) return true;
            }
            return false;
        };
        const auto towards = [&](int q, int r) { // One hex at a time
            int best = 0, least = 1 << 20;
            for (int n = 1; n < 7; ++n) if (const int x = q - m_offsets[n][0], y = r - m_offsets[n][1], d = std::abs(x) + std::abs(y) + std::abs(x + y); d < least) least = d, best = n;
            return best;
        };
        const auto walk = [&](int q, int r, int steps) {
            for (int s = 0; s < steps && (q || r) && m_animals[i].alive; ++s) { const int n = towards(q, r); move(i, neighbour(m_animals[i].cell, m_offsets[n][0], m_offsets[n][1])); q -= m_offsets[n][0], r -= m_offsets[n][1]; }
        };
        const auto tell = [&](const char* does, const Thing& t, const Rule& rule) { if (m_tells) m_animals[i].why = std::string(does) + " " + nameOf(t) + ", because: " + reason(rule, t.traits, me); };

        // Away from what it fears
        if (see(std::min(sight, 2), [&](const Thing& t, int, int q, int r, int d) {
                if (t.what != Thing::Other || !m_animals[i].rules[Fears].fits(t.traits, me)) return false;
                tell("runs from", t, m_animals[i].rules[Fears]);
                if (d) walk(-3 * q, -3 * r, hops); else { const auto& o = m_offsets[1 + m_random.below(6)]; walk(o[0], o[1], 1); }
                return true;
            })) return;

        // To what it eats
        if (a->fat < a->mostFat() * 9 / 10 && a->load < a->stomachHolds())
        {
            const bool hunts = a->fat < a->mostFat() * m_laws.hunts / 1000;
            Thing food{}; int at = 0, fq = 0, fr = 0, fd = 0;
            if (see(sight, [&](const Thing& t, int c, int q, int r, int d) { if (t.what == Thing::House || (t.what == Thing::Other && !hunts) || !m_animals[i].rules[Eats].fits(t.traits, me)) return false; food = t, at = c, fq = q, fr = r, fd = d; return true; }))
            {
                tell(fd > hops ? "goes to" : "eats", food, a->rules[Eats]);
                walk(fq, fr, hops);
                if (fd <= hops && m_animals[i].alive) eat(i, food, at);
                return;
            }
        }
        else if (a->fat >= a->mostFat() * 9 / 10 && a->age > 60 && !m_lines[a->line].kept) // Or finds a mate
        {
            int mate = -1, mq = 0, mr = 0, md = 0;
            for (const auto& [q, r, d] : m_offsets)
            {
                if (d > sight || mate >= 0) break;
                for (int k = m_cells[neighbour(a->cell, q, r)].first; k >= 0; k = m_animals[k].next)
                    if (k != i && m_animals[k].alive && m_animals[k].line == a->line && m_animals[k].age > 60 && m_animals[k].fat > m_animals[k].mostFat() / 2) { mate = k, mq = q, mr = r, md = d; break; }
            }
            if (mate >= 0 && md > 1) { if (m_tells) a->why = "goes to a mate"; walk(mq, mr, hops); return; }
            if (mate >= 0 || m_random.oneIn(40)) { if (m_tells) a->why = "has young"; breed(i, mate < 0 ? i : mate); return; } // Alone if it must
        }

        // To what it likes, or about
        if (see(sight, [&](const Thing& t, int, int q, int r, int) { if (!m_animals[i].rules[Likes].fits(t.traits, me)) return false; tell("stays near", t, m_animals[i].rules[Likes]); walk(q, r, 1); return true; }) && !m_random.oneIn(4)) return;
        if (m_tells && a->why.empty()) a->why = "looks around";
        const auto& o = m_offsets[1 + m_random.below(6)];
        if (m_animals[i].alive) walk(o[0], o[1], 1);
    }

    /// The parts of a rule that decided it, with what was measured
    static std::string reason(const Rule& r, const Traits& t, const Traits& me)
    {
        if (r.kind == Rule::Term) return r.say() + " [" + std::to_string((t[r.trait] + 5) / 10) + "%]";
        if (r.kind == Rule::Not) return r.say();
        std::string s;
        for (const Rule& p : r.parts) if (p.fits(t, me)) { s += (s.empty() ? "" : " and ") + reason(p, t, me); if (r.kind == Rule::Any) break; }
        return s;
    }

    void eat(int i, const Thing& food, int at)
    {
        Animal&       a = m_animals[i];
        Cell&         cell = m_cells[at];
        const int64_t room = a.mostFat() - a.fat, bite = 10 * a.genes[GSize];
        int64_t       taken = 0;
        const Substances made = m_laws.gut ? madeOf(food, cell) : Substances{};
        const int64_t holds = m_laws.gut ? a.stomachHolds() - a.load : INT64_MAX;
        int64_t       mineral = 0;
        bool          gotSeed = false;
        if (food.what == Thing::Plant)
        {
            Patch& p = cell.plants[food.index];
            taken = std::min({ p.energy - m_laws.leaves, bite, holds, room * 1000 / a.stomach + 1 });
            taken = taken * (1000 - p.pointed / 2) / 1000; // Thorns make for small bites
            a.seed = mutated(p, food.index), a.seedKind = food.index;
            gotSeed = food.index == 1 && m_laws.seeds;
            mineral = p.mineral * taken / p.energy, p.mineral -= mineral;
            p.energy -= taken;
        }
        else if (food.what == Thing::Carcass) taken = std::min({ cell.carcass, 3 * bite, holds, room * 1000 / a.stomach + 1 }), mineral = cell.carcassMineral * taken / cell.carcass, cell.carcassMineral -= mineral, cell.carcass -= taken;
        else
        {
            Animal&   b = m_animals[food.index];
            const int chance = std::clamp(m_laws.catches - int(m_laws.hides * std::min<int64_t>(cell.plants[0].energy + cell.plants[1].energy, CAP) / CAP) + (a.genes[GSpeed] - b.genes[GSpeed]) / 2 + (a.genes[GSize] - b.genes[GSize]) / 2, 20, 900);
            if (!b.alive || m_random.below(1000) >= chance) return;
            const int64_t hurt = std::min<int64_t>(a.fat, int64_t(b.genes[GPointed]) * a.genes[GSize] / 100);
            a.fat -= hurt, m_heat += hurt;
            die(b, 2);
            Cell& there = m_cells[b.cell];
            taken = std::min({ there.carcass, 5 * bite, holds, room * 1000 / a.stomach + 1 }), mineral = there.carcassMineral * taken / there.carcass, there.carcassMineral -= mineral, there.carcass -= taken;
        }
        if (mineral) // Its young will need as much as it has itself. The rest goes back at once
        {
            const int64_t keeps = std::clamp<int64_t>(2 * mineralsOf(a) - a.mineral, 0, mineral);
            a.mineral += keeps, m_cells[a.cell].soil += mineral - keeps;
        }
        auto& ate = m_ate[a.line][food.what == Thing::Plant ? food.index : food.what == Thing::Carcass ? 3 : 4];
        if (!m_laws.gut)
        {
            const int64_t used = std::min(taken * a.stomach / 1000, a.mostFat() - a.fat);
            a.fat += used, ate += used, m_cells[a.cell].litter += taken - used;
            return;
        }
        const Substances gut = gutOf(a.genes);
        int64_t          used = 0;
        for (int s = 0; s < Poison; ++s) used += taken * made[s] / 1000 * (m_laws.gut == 2 ? gut[s] : gut[s] * gut[s] / 1000) / 1000 * m_laws.yields / 1000;
        used = std::min(used, a.mostFat() - a.fat);
        a.fat += used, ate += used, a.load += taken - used;
        // A gut for shell grinds seeds, unless their coat is tougher than that
        if (gotSeed && a.seeds.size() < 6 && (!m_laws.coats || m_random.below(1000) < std::clamp(200 + a.seed.coat - gut[Shell], 20, 1000))) a.seeds.push_back({ a.passed + a.load, a.seed });
        // What is no good fills the stomach until it has passed
        const int64_t poison = taken * made[Poison] / 1000, clears = bite * gut[Poison] / 1000 * 4 / 10;
        if (poison > clears) spend(a, 4 * (poison - clears), 4);
    }

    void breed(int i, int j)
    {
        Animal child;
        const Animal &a = m_animals[i], &b = m_animals[j];
        child.line = a.line, child.cell = a.cell, child.generation = std::max(a.generation, b.generation) + 1;
        for (int g = 0; g < genes(); ++g)
        {
            child.genes[g] = (m_random.oneIn(2) ? a : b).genes[g];
            if (m_random.oneIn(6)) child.genes[g] = std::clamp(child.genes[g] + m_random.around(100), g == GSize ? 60 : 0, 1000);
        }
        for (int d = 0; d < DRIVES; ++d)
        {
            const bool first = m_random.oneIn(2);
            child.rules[d] = (first ? a : b).rules[d];
            const int often = d == Eats ? m_laws.diets : 12;
            if (m_random.oneIn(often)) child.rules[d] = Rule::cross(child.rules[d], (first ? b : a).rules[d], m_random);
            if (m_random.oneIn(often)) child.rules[d].mutate(m_random);
        }
        const int64_t needs = child.body() + child.mostFat() / 4;
        if (needs > a.fat * 7 / 10) return; // Too big for now
        if (m_laws.soil)
        {
            child.mineral = mineralsOf(child);
            if (m_animals[i].mineral < child.mineral) return; // It has not eaten enough of what makes bones
            m_animals[i].mineral -= child.mineral;
        }
        m_animals[i].fat -= needs, child.fat = needs - child.body();
        child.seenRed = child.genes[GRed];
        for (int t = 0; t < 40; ++t) if (const Animal& o = m_animals[m_random.below(int(m_animals.size()))]; o.line == child.line && o.alive) { child.seenRed = o.genes[GRed]; break; }
        child.stomach = stomach(child);
        m_animals.push_back(child); // Joins its cell at the end of the step
    }

    uint64_t fingerprint() const
    {
        uint64_t h = 1469598103934665603ull;
        const auto add = [&](int64_t v) { h = (h ^ uint64_t(v)) * 1099511628211ull; };
        for (const Animal& a : m_animals) { add(a.cell), add(a.fat); for (int g = 0; g < genes(); ++g) add(a.genes[g]); }
        for (const Cell& c : m_cells) for (const Patch& p : c.plants) add(p.energy), add(p.red);
        return h;
    }
};

int main(int count, char** words)
try
{
    uint64_t seed = 1;
    int      years = 200;
    bool     shuffled = false, free = false;
    std::string out, file;
    for (int i = 1; i < count; ++i)
    {
        const std::string w = words[i];
        if (w == "--seed" && i + 1 < count) seed = std::stoull(words[++i]);
        else if (w == "--years" && i + 1 < count) years = std::stoi(words[++i]);
        else if (w == "--out" && i + 1 < count) out = words[++i];
        else if (w == "--shuffled") shuffled = true;
        else if (w == "--free") free = true;
        else file = w;
    }
    std::ifstream in(file);
    if (!in) throw std::runtime_error("PROBLEM no such file: " + file);
    World world(nlohmann::json::parse(in), seed, shuffled, free);
    std::ofstream table(out);
    if (table.is_open())
    {
        table << "year,line,count,generation,redRule,terms,breadth,hunger,age,eaten,frost,poisoned";
        for (const char* g : GENE_NAMES) table << ',' << g;
        for (const char* s : SOURCES) table << ",ate_" << s;
        table << ",fatAtFrost,fewest,coat,spreads,carried,own";
        table << '\n';
    }

    const auto write = [&](int year) {
        for (size_t l = 0; l < world.m_lines.size(); ++l)
        {
            int64_t n = 0, generation = 0, red = 0, terms = 0, stomach = 0;
            std::array<int64_t, GENES> sums{};
            for (const Animal& a : world.m_animals)
                if (a.line == int(l)) { ++n, generation += a.generation, red += a.rules[Eats].uses(Red), terms += a.rules[Eats].terms(), stomach += a.breadth; for (int g = 0; g < GENES; ++g) sums[g] += a.genes[g]; }
            const int64_t by = std::max<int64_t>(n, 1);
            table << year << ',' << world.m_lines[l].name << ',' << n << ',' << generation / by << ',' << red * 1000 / by << ',' << terms * 100 / by << ',' << stomach / by;
            for (int d : world.m_deaths[l]) table << ',' << d;
            for (int64_t s : sums) table << ',' << s / by;
            for (int64_t e : world.m_ate[l]) table << ',' << e;
            table << ',' << world.m_winter[l][0] << ',' << world.m_winter[l][1] << ",0,0,0,0\n";
            world.m_deaths[l] = {}, world.m_ate[l] = {};
        }
        for (int k = 0; k < KINDS; ++k)
        {
            int64_t n = 0, red = 0, green = 0, blue = 0, pointed = 0, energy = 0, poison = 0, coat = 0, spreads = 0;
            for (const Cell& c : world.m_cells) if (const Patch& p = c.plants[k]; p.energy) ++n, red += p.red, green += p.green, blue += p.blue, pointed += p.pointed, energy += p.energy, poison += p.poison, coat += p.coat, spreads += p.spreads;
            const int64_t by = std::max<int64_t>(n, 1);
            table << year << ',' << PLANTS[k] << ',' << n << ",0,0,0," << energy / by << ",0,0,0,0,0," << red / by << ',' << green / by << ',' << blue / by << ",0,0,0," << pointed / by << ",0," << poison / by << ",0,0,0,0,0,0,0,0,0,0,0,0," << coat / by << ',' << spreads / by << ',' << (k == 1 ? world.m_carried : 0) << ',' << (k == 1 ? world.m_own : 0) << '\n';
        }
        world.m_carried = world.m_own = 0;
    };
    write(0);
    for (int year = 1; year <= years; ++year)
    {
        for (int s = 0; s < YEAR; ++s)
        {
            world.m_tells = year == years && s == YEAR - 1;
            world.step();
            if (world.m_animals.size() > 60000) throw std::runtime_error("PROBLEM it got out of hand: over 60000 animals");
        }
        if (!world.balances()) throw std::runtime_error("PROBLEM energy came from nowhere in year " + std::to_string(year));
        write(year);
    }

    printf("strays %d\n", world.m_strays);
    printf("poison%s\n", world.warnings().c_str());
    {
        std::array<int, KINDS> own{}; int houses = 0;
        for (const Cell& c : world.m_cells) { houses += c.house; for (int k = 0; k < KINDS; ++k) own[k] += c.suits[k] == 1000; }
        printf("land grass %d berries %d cubecaps %d houses %d, in thousandths\n", own[0] * 1000 / CELLS, own[1] * 1000 / CELLS, own[2] * 1000 / CELLS, houses * 1000 / CELLS);
    }
    printf("fingerprint %016llx\n", (unsigned long long)world.fingerprint());
    for (size_t l = 0; l < world.m_lines.size(); ++l)
    {
        std::map<std::string, int> said[DRIVES];
        int n = 0;
        for (const Animal& a : world.m_animals) if (a.line == int(l)) { ++n; for (int d = 0; d < DRIVES; ++d) ++said[d][a.rules[d].say()]; }
        printf("%s: %d\n", world.m_lines[l].name.c_str(), n);
        for (int d = 0; d < DRIVES && n; ++d)
        {
            const auto most = std::ranges::max_element(said[d], {}, [](const auto& s) { return s.second; });
            printf("  %s: %s   (%d%% say it just so, %zu ways in all)\n", DRIVE_NAMES[d], most->first.c_str(), most->second * 100 / n, said[d].size());
        }
        int shown = 0;
        for (const Animal& a : world.m_animals) if (a.line == int(l) && !a.why.empty() && a.why.find("because") != std::string::npos && shown < 2) ++shown, printf("  one of them %s\n", a.why.c_str());
    }
}
catch (const std::exception& e)
{
    std::string what = e.what();
    fprintf(stderr, "%s%s\n", what.starts_with("PROBLEM") ? "" : "PROBLEM ", what.c_str());
    return 1;
}
