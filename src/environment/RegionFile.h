/**
 * @file RegionFile.h
 * @brief A region in a single file: land, roads, level and what is known about it. docs/region-format.md describes every byte.
 *
 * Regions are made to be shared, so nothing in a file is taken on trust. Whatever is damaged or makes no sense throws, and
 * nothing is allocated by what a file claims without a limit.
 */

#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/// Every part of a file has one. Parts that belong to no tile are at row 0, column 0.
struct RegionKey
{
    std::array<char, 4> kind{};
    std::int32_t        row = 0, col = 0;

    RegionKey() = default;
    /** @param letters Four of them, such as INFO. */
    RegionKey(std::string_view letters, int row = 0, int col = 0);

    std::string text() const; ///< For messages.
    auto operator<=>(const RegionKey&) const = default;
};

/// How a part is kept.
enum class RegionPacking : std::uint8_t
{
    Plain    = 0,
    Deflated = 1, ///< By zlib.
    Numbers  = 2, ///< Four bytes each, as the difference to the one before, all first bytes first. Then by zlib.
};

struct RegionPart
{
    RegionKey                 key;
    std::vector<std::uint8_t> bytes;
    RegionPacking             packing = RegionPacking::Deflated;
};

/**
 * @brief An open file. It never changes while it is open, so any number of threads can read from it.
 */
class RegionFile
{
public:
    static constexpr std::string_view EXTENSION = ".region";
    static constexpr std::uint32_t    VERSION   = 1; ///< Of the format. Landfall has to write the same one.

    /** @throws std::runtime_error if it is not a region that this game can read. */
    explicit RegionFile(const std::filesystem::path& path);
    ~RegionFile();

    RegionFile(const RegionFile&) = delete;
    RegionFile& operator=(const RegionFile&) = delete;

    static bool isOne(const std::filesystem::path& path) { return path.extension() == EXTENSION; }

    bool has(const RegionKey& key) const { return m_entries.contains(key); }

    /**
     * @brief A part as it was put in.
     * @param most Bytes. A longer part counts as damaged.
     * @return Nothing if there is no such part.
     * @throws std::runtime_error if it is damaged.
     */
    std::optional<std::vector<std::uint8_t>> read(const RegionKey& key, std::size_t most) const;
    std::string readText(const RegionKey& key, std::size_t most) const; ///< Throws also if it is missing.

    /** @brief Reads every part. @throws std::runtime_error if one is damaged. */
    void check() const;

    const std::filesystem::path& path() const { return m_path; }
    std::uint64_t bytes() const { return m_bytes; } ///< Size of the file.

    /**
     * @brief Changes some parts, or adds them. All else stays where it is, also for those who have the file open.
     *
     * New parts go to the end, and only then does the file point to them: whatever goes wrong before leaves it as it was. What
     * they replace still takes its room.
     *
     * @throws std::runtime_error if it can't be written.
     */
    static void replace(const std::filesystem::path& path, const std::vector<RegionPart>& parts);

private:
    friend class RegionWriter;

    struct Entry
    {
        std::uint64_t at = 0;
        std::uint32_t stored = 0, full = 0, sum = 0; ///< Bytes in the file, bytes when unpacked, and the checksum of those in the file.
        RegionPacking packing = RegionPacking::Plain;
    };
    using Entries = std::map<RegionKey, Entry>;

    std::vector<std::uint8_t> readAt(std::uint64_t at, std::size_t count) const;
    void readEntries();

    static std::vector<std::uint8_t> pack(std::span<const std::uint8_t> bytes, RegionPacking packing);
    static std::vector<std::uint8_t> unpack(const std::vector<std::uint8_t>& packed, std::size_t full, RegionPacking packing);
    /// Writes a part and notes it in the list. Returns where the next one goes.
    static std::uint64_t append(int file, std::uint64_t at, const RegionPart& part, Entries& entries);
    /// Writes the list at the end, and has the file point to it.
    static void conclude(int file, std::uint64_t at, const Entries& entries, std::uint64_t edition);

    std::filesystem::path m_path;
    int                   m_file    = -1;
    std::uint64_t         m_bytes   = 0;
    std::uint64_t         m_edition = 0; ///< Counts the changes.
    Entries               m_entries;
};

/**
 * @brief Writes a new file. It appears under its name only when it is complete, and has been read again to be sure.
 */
class RegionWriter
{
public:
    /** @throws std::runtime_error if it can't be written. */
    explicit RegionWriter(std::filesystem::path path);
    ~RegionWriter(); ///< Leaves nothing behind if it was not finished.

    RegionWriter(const RegionWriter&) = delete;
    RegionWriter& operator=(const RegionWriter&) = delete;

    void add(const RegionPart& part);

    /** @throws std::runtime_error if there is a file of that name by now, which stays. */
    void finish();

private:
    std::filesystem::path m_path, m_fresh;
    int                   m_file = -1;
    std::uint64_t         m_at   = 0;
    RegionFile::Entries   m_entries;
};
