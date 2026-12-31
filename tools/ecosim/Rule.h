/**
 * @file Rule.h
 * @brief What a critter eats, fears and likes: a rule about what can be measured, such as "red and smaller than me".
 *
 * A rule is data. It can be read from JSON, said in plain words, mutated and crossed with another, and always stays a valid rule.
 * Everything is a whole number from 0 to 1000, so that every computer comes to the same answer.
 */

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <vector>

/// What can be measured about a thing, and after those, about the moment and whoever is asking
enum Trait { Red, Green, Blue, Bright, Size, Speed, Warm, Wet, Loud, Pointed, Square, Tall, Dark, Hungry, Cold, TRAITS };
constexpr int OF_THINGS = Dark; ///< The traits before this one belong to a thing.
constexpr std::array<const char*, TRAITS> TRAIT_NAMES{ "red", "green", "blue", "bright", "size", "speed", "warm", "wet", "loud", "pointed", "square", "tall", "dark", "hungry", "cold" };
using Traits = std::array<int, TRAITS>;

/// The same numbers on every computer, unlike those of the standard library
struct Random
{
    uint64_t state;
    uint64_t next()
    {
        uint64_t z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    int  below(int n) { return int((next() >> 33) % uint64_t(n)); }
    bool oneIn(int n) { return below(n) == 0; }
    int  around(int spread) { return below(spread + 1) + below(spread + 1) - spread; } ///< Mostly small, both ways.
};

struct Rule
{
    enum Kind { Term, All, Any, Not } kind = Term;
    int  trait = Red;
    bool over = true;
    bool mine = false; ///< Whether `than` is in thousandths of the critter's own, instead of a value.
    int  than = 500;
    std::vector<Rule> parts;

    static constexpr int MOST_TERMS = 8, MOST_DEPTH = 4;

    bool fits(const Traits& thing, const Traits& me) const
    {
        switch (kind)
        {
        case Term:
        {
            const int limit = mine ? me[trait] * than / 1000 : than;
            return over ? thing[trait] > limit : thing[trait] < limit;
        }
        case All: return std::ranges::all_of(parts, [&](const Rule& r) { return r.fits(thing, me); });
        case Any: return std::ranges::any_of(parts, [&](const Rule& r) { return r.fits(thing, me); });
        case Not: return !parts[0].fits(thing, me);
        }
        return false;
    }

    int terms() const { int n = kind == Term; for (const Rule& r : parts) n += r.terms(); return n; }
    int depth() const { int n = 0; for (const Rule& r : parts) n = std::max(n, r.depth()); return n + 1; }
    bool uses(int t) const { return kind == Term ? trait == t : std::ranges::any_of(parts, [&](const Rule& r) { return r.uses(t); }); }

    // ---- To and from JSON, where the numbers are per cent ----

    static Rule read(const nlohmann::json& j, const std::string& where)
    {
        const auto wrong = [&](const std::string& what) { return std::runtime_error("PROBLEM " + where + ": " + what); };
        if (!j.is_object()) throw wrong("a rule has to be an object");
        Rule r;
        for (const auto& [word, k] : { std::pair{ "all", All }, std::pair{ "any", Any } })
            if (j.contains(word))
            {
                r.kind = k;
                if (!j[word].is_array() || j[word].empty()) throw wrong(std::string(word) + " needs a list of rules");
                for (size_t i = 0; i < j[word].size(); ++i) r.parts.push_back(read(j[word][i], where + "." + word + "[" + std::to_string(i) + "]"));
                return r;
            }
        if (j.contains("not")) { r.kind = Not; r.parts.push_back(read(j["not"], where + ".not")); return r; }
        const bool now = j.contains("now");
        if (!now && !j.contains("trait")) throw wrong("needs one of: all, any, not, trait, now");
        const std::string name = j.at(now ? "now" : "trait");
        const auto        found = std::ranges::find(TRAIT_NAMES, name);
        if (found == TRAIT_NAMES.end() || (found - TRAIT_NAMES.begin() >= OF_THINGS) != now)
        {
            std::string known;
            for (int t = now ? OF_THINGS : 0; t < (now ? int(TRAITS) : OF_THINGS); ++t) known += std::string(known.empty() ? "" : ", ") + TRAIT_NAMES[t];
            throw wrong("\"" + name + "\" can't be measured. These can: " + known);
        }
        r.trait = int(found - TRAIT_NAMES.begin());
        if (j.contains("over") == j.contains("under")) throw wrong("needs either over or under");
        r.over = j.contains("over");
        const auto& than = j[r.over ? "over" : "under"];
        r.mine = than.is_object();
        if (r.mine && (now || !than.contains("mine"))) throw wrong("compare with a number, or with {\"mine\": 100}, only for traits");
        const auto& number = r.mine ? than["mine"] : than;
        if (!number.is_number_integer() || number < 0 || number > (r.mine ? 400 : 100)) throw wrong(r.mine ? "mine goes from 0 to 400" : "the number goes from 0 to 100");
        r.than = int(number) * 10;
        return r;
    }

    // ---- In plain words ----

    std::string say(bool inside = false) const
    {
        if (kind == Not) return "not (" + parts[0].say() + ")";
        if (kind != Term)
        {
            std::string s;
            for (const Rule& r : parts) s += (s.empty() ? "" : kind == All ? " and " : " or ") + r.say(true);
            return inside && parts.size() > 1 ? "(" + s + ")" : s;
        }
        const std::string percent = std::to_string((than + 5) / 10) + "%";
        if (trait >= OF_THINGS) return std::string("it is ") + (over ? "" : "not ") + "that " + TRAIT_NAMES[trait] + " (" + percent + ")";
        if (mine) return std::string(over ? "more " : "less ") + TRAIT_NAMES[trait] + " than " + (than == 1000 ? "me" : percent + " of me");
        return std::string(TRAIT_NAMES[trait]) + (over ? " over " : " under ") + percent;
    }

    // ---- Changing ----

    Rule& pick(Random& random)
    {
        if (parts.empty() || random.oneIn(3)) return *this;
        return parts[random.below(int(parts.size()))].pick(random);
    }

    static Rule any(Random& random)
    {
        Rule r;
        r.trait = random.below(TRAITS), r.over = random.oneIn(2), r.mine = r.trait < OF_THINGS && random.oneIn(3);
        r.than  = r.mine ? 500 + random.below(1001) : 50 + random.below(901);
        return r;
    }

    void mutate(Random& random)
    {
        const Rule before = *this;
        Rule&      r = pick(random);
        const int  how = random.below(10);
        if (r.kind == Term && how < 5) r.than = std::clamp(r.than + random.around(150), 0, r.mine ? 4000 : 1000);
        else if (r.kind == Term && how < 6) r = any(random);
        else if (how < 8)
        {
            Rule both;
            both.kind = random.oneIn(2) ? All : Any;
            both.parts = { r, any(random) };
            r = both;
        }
        else if (r.kind != Term) { Rule one = r.parts[random.below(int(r.parts.size()))]; r = one; } // Simpler again
        else r.over = random.oneIn(4) ? !r.over : r.over;
        if (terms() > MOST_TERMS || depth() > MOST_DEPTH) *this = before;
    }

    static Rule cross(const Rule& a, const Rule& b, Random& random)
    {
        Rule child = a, from = b;
        const Rule part = from.pick(random);
        child.pick(random) = part;
        return child.terms() > MOST_TERMS || child.depth() > MOST_DEPTH ? a : child;
    }
};
