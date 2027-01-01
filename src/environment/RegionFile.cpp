#include "environment/RegionFile.h"

#include <algorithm>
#include <bit>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <format>
#include <stdexcept>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

namespace fs = std::filesystem;

static_assert(std::endian::native == std::endian::little, "Region files are little-endian, and read as they are");

namespace {

using Bytes = std::vector<std::uint8_t>;

// As PNG does it: the first byte is no letter, and the line ends are ruined by whatever takes the file for text
constexpr std::array<std::uint8_t, 8> SIGNATURE{ 0x89, 'R', 'G', 'N', '\r', '\n', 0x1A, '\n' };
constexpr std::uint32_t VERSION = RegionFile::VERSION;

constexpr std::uint64_t SLOTS = 16, SLOT = 32, BEGINNING = SLOTS + 2 * SLOT; // Bytes
constexpr std::size_t   ENTRY = 40;
constexpr std::size_t   MOST_ENTRIES = 1 << 16;   // The largest region has 60 x 60 tiles of four channels
constexpr std::size_t   MOST_BYTES   = 1u << 28;  // Of any part

/// Where the list of parts is. There are two, and the later one that is whole counts.
struct Slot
{
    std::uint64_t edition = 0, at = 0;
    std::uint32_t count = 0, sum = 0; ///< Entries, and their checksum.
    std::uint32_t nothing = 0, own = 0; ///< The checksum of all before it.
};
static_assert(sizeof(Slot) == SLOT);

/// One line of the list.
struct Line
{
    std::array<char, 4> kind{};
    std::int32_t  row = 0, col = 0;
    std::uint32_t packing = 0;
    std::uint64_t at = 0;
    std::uint32_t stored = 0, full = 0, sum = 0, nothing = 0;
};
static_assert(sizeof(Line) == ENTRY);

std::uint32_t sumOf(const void* bytes, std::size_t count)
{
    return static_cast<std::uint32_t>(crc32_z(0, static_cast<const Bytef*>(bytes), count));
}

[[noreturn]] void failed(const std::string& what) { throw std::runtime_error(what + ": " + std::strerror(errno)); }

void writeAt(int file, std::uint64_t at, const void* from, std::size_t count)
{
    const auto* bytes = static_cast<const std::uint8_t*>(from);
    while (count > 0)
    {
        const ssize_t written = pwrite(file, bytes, count, static_cast<off_t>(at));
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) failed("The region could not be written");
        bytes += written, at += static_cast<std::uint64_t>(written), count -= static_cast<std::size_t>(written);
    }
}

void settle(int file)
{
    if (fsync(file) != 0) failed("The region could not be written");
}

} // namespace

// -------------------------------------------------------------------------
// Parts
// -------------------------------------------------------------------------

RegionKey::RegionKey(std::string_view letters, int row, int col)
    : row(row)
    , col(col)
{
    if (letters.size() != kind.size()) throw std::logic_error("The kind of a part has four letters");
    std::ranges::copy(letters, kind.begin());
}

std::string RegionKey::text() const
{
    std::string letters(kind.begin(), kind.end());
    for (char& c : letters)
        if (c < ' ' || c > '~') c = '?';
    return std::format("{} {} {}", letters, row, col);
}

Bytes RegionFile::pack(std::span<const std::uint8_t> bytes, RegionPacking packing)
{
    if (packing == RegionPacking::Plain) return { bytes.begin(), bytes.end() };

    Bytes apart;
    if (packing == RegionPacking::Numbers)
    {
        if (bytes.size() % 4 != 0) throw std::logic_error("Numbers have four bytes each");
        const std::size_t count = bytes.size() / 4;
        apart.resize(bytes.size());
        std::uint32_t before = 0;
        for (std::size_t i = 0; i < count; ++i)
        {
            std::uint32_t number;
            std::memcpy(&number, bytes.data() + 4 * i, 4);
            const std::uint32_t step = number - before;
            before = number;
            for (std::size_t b = 0; b < 4; ++b) apart[b * count + i] = static_cast<std::uint8_t>(step >> (8 * b));
        }
        bytes = apart;
    }
    uLongf size = compressBound(static_cast<uLong>(bytes.size()));
    Bytes  packed(size);
    if (compress2(packed.data(), &size, bytes.data(), static_cast<uLong>(bytes.size()), 6) != Z_OK) throw std::runtime_error("A part of the region could not be packed");
    packed.resize(size);
    return packed;
}

Bytes RegionFile::unpack(const Bytes& packed, std::size_t full, RegionPacking packing)
{
    if (packing == RegionPacking::Plain)
    {
        if (packed.size() != full) throw std::runtime_error("it has the wrong size");
        return packed;
    }
    if (packing != RegionPacking::Deflated && packing != RegionPacking::Numbers) throw std::runtime_error("it is packed in a way that this game doesn't know");

    Bytes  bytes(full);
    uLongf size = static_cast<uLongf>(full);
    std::uint8_t none = 0; // zlib wants a place to write to, even for nothing
    if (uncompress(full > 0 ? bytes.data() : &none, &size, packed.data(), static_cast<uLong>(packed.size())) != Z_OK || size != full)
        throw std::runtime_error("it can't be unpacked");
    if (packing == RegionPacking::Deflated) return bytes;

    if (full % 4 != 0) throw std::runtime_error("it has the wrong size");
    const std::size_t count = full / 4;
    Bytes         numbers(full);
    std::uint32_t number = 0;
    const std::uint8_t *a = bytes.data(), *b = a + count, *c = b + count, *d = c + count;
    for (std::size_t i = 0; i < count; ++i)
    {
        number += static_cast<std::uint32_t>(a[i]) | static_cast<std::uint32_t>(b[i]) << 8 | static_cast<std::uint32_t>(c[i]) << 16 | static_cast<std::uint32_t>(d[i]) << 24;
        std::memcpy(numbers.data() + 4 * i, &number, 4);
    }
    return numbers;
}

// -------------------------------------------------------------------------
// Reading
// -------------------------------------------------------------------------

RegionFile::RegionFile(const fs::path& path)
    : m_path(path)
{
    m_file = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (m_file < 0) failed(path.string() + " can't be opened");
    try { readEntries(); }
    catch (const std::exception& error)
    {
        close(m_file);
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}

RegionFile::~RegionFile() { close(m_file); }

Bytes RegionFile::readAt(std::uint64_t at, std::size_t count) const
{
    if (at > m_bytes || count > m_bytes - at) throw std::runtime_error("it goes on after the end of the file");
    Bytes       bytes(count);
    std::size_t done = 0;
    while (done < count)
    {
        const ssize_t got = pread(m_file, bytes.data() + done, count - done, static_cast<off_t>(at + done));
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) throw std::runtime_error("it can't be read");
        done += static_cast<std::size_t>(got);
    }
    return bytes;
}

void RegionFile::readEntries()
{
    struct stat about{};
    if (fstat(m_file, &about) != 0 || !S_ISREG(about.st_mode)) throw std::runtime_error("this is not a file");
    m_bytes = static_cast<std::uint64_t>(about.st_size);
    if (m_bytes < BEGINNING) throw std::runtime_error("this is not a region");

    const Bytes head = readAt(0, BEGINNING);
    if (!std::equal(SIGNATURE.begin(), SIGNATURE.end(), head.begin())) throw std::runtime_error("this is not a region");
    std::uint32_t version = 0;
    std::memcpy(&version, head.data() + SIGNATURE.size(), sizeof(version));
    if (version != VERSION) throw std::runtime_error(std::format("this is a region of version {}, and the game knows version {}", version, VERSION));

    std::array<Slot, 2> slots;
    std::memcpy(slots.data(), head.data() + SLOTS, sizeof(slots));
    if (slots[1].edition > slots[0].edition) std::swap(slots[0], slots[1]);
    for (const Slot& slot : slots)
    {
        if (slot.edition == 0 || slot.own != sumOf(&slot, offsetof(Slot, own)) || slot.count > MOST_ENTRIES) continue;
        Bytes list;
        try { list = readAt(slot.at, slot.count * ENTRY); }
        catch (const std::runtime_error&) { continue; }
        if (slot.sum != sumOf(list.data(), list.size())) continue;

        for (std::size_t i = 0; i < slot.count; ++i)
        {
            Line line;
            std::memcpy(&line, list.data() + i * ENTRY, ENTRY);
            m_entries[RegionKey({ line.kind.data(), line.kind.size() }, line.row, line.col)] =
                Entry{ line.at, line.stored, line.full, line.sum, static_cast<RegionPacking>(std::min(line.packing, 255u)) };
        }
        m_edition = slot.edition;
        return;
    }
    throw std::runtime_error("the list of its parts is damaged");
}

std::optional<Bytes> RegionFile::read(const RegionKey& key, std::size_t most) const
{
    const auto found = m_entries.find(key);
    if (found == m_entries.end()) return std::nullopt;
    const Entry& entry = found->second;
    try
    {
        if (entry.full > most) throw std::runtime_error("it is too large");
        const Bytes packed = readAt(entry.at, entry.stored);
        if (sumOf(packed.data(), packed.size()) != entry.sum) throw std::runtime_error("it is damaged");
        return unpack(packed, entry.full, entry.packing);
    }
    catch (const std::runtime_error& error) { throw std::runtime_error(std::format("{}, part {}: {}", m_path.string(), key.text(), error.what())); }
}

std::string RegionFile::readText(const RegionKey& key, std::size_t most) const
{
    const auto bytes = read(key, most);
    if (!bytes) throw std::runtime_error(m_path.string() + " has no part " + key.text());
    return { bytes->begin(), bytes->end() };
}

void RegionFile::check() const
{
    for (const auto& [key, entry] : m_entries) (void)read(key, MOST_BYTES);
}

// -------------------------------------------------------------------------
// Writing
// -------------------------------------------------------------------------

std::uint64_t RegionFile::append(int file, std::uint64_t at, const RegionPart& part, Entries& entries)
{
    if (part.bytes.size() > MOST_BYTES) throw std::runtime_error("A part of the region is too large: " + part.key.text());
    const Bytes packed = pack(part.bytes, part.packing);
    writeAt(file, at, packed.data(), packed.size());
    entries[part.key] = { at, static_cast<std::uint32_t>(packed.size()), static_cast<std::uint32_t>(part.bytes.size()),
                          sumOf(packed.data(), packed.size()), part.packing };
    return at + packed.size();
}

void RegionFile::conclude(int file, std::uint64_t at, const Entries& entries, std::uint64_t edition)
{
    if (entries.size() > MOST_ENTRIES) throw std::runtime_error("The region has too many parts");
    std::vector<Line> lines;
    lines.reserve(entries.size());
    for (const auto& [key, entry] : entries)
        lines.push_back({ key.kind, key.row, key.col, static_cast<std::uint32_t>(entry.packing), entry.at, entry.stored, entry.full, entry.sum, 0 });

    Slot slot{ .edition = edition, .at = at, .count = static_cast<std::uint32_t>(lines.size()), .sum = sumOf(lines.data(), lines.size() * ENTRY) };
    slot.own = sumOf(&slot, offsetof(Slot, own));
    writeAt(file, at, lines.data(), lines.size() * ENTRY);
    settle(file); // All of it has to be there before anything points to it
    writeAt(file, SLOTS + edition % 2 * SLOT, &slot, sizeof(slot));
    settle(file);
}

void RegionFile::replace(const fs::path& path, const std::vector<RegionPart>& parts)
{
    struct Open
    {
        int file;
        ~Open() { if (file >= 0) close(file); }
    } const out{ open(path.c_str(), O_RDWR | O_CLOEXEC) };
    if (out.file < 0) failed(path.string() + " can't be changed");
    if (flock(out.file, LOCK_EX) != 0) failed(path.string() + " can't be changed");

    const RegionFile before(path); // Only now, so that nobody else changes it meanwhile
    Entries          entries = before.m_entries;
    std::uint64_t    at = before.m_bytes;
    for (const RegionPart& part : parts) at = append(out.file, at, part, entries);
    conclude(out.file, at, entries, before.m_edition + 1);
}

RegionWriter::RegionWriter(fs::path path)
    : m_path(std::move(path))
    , m_fresh(m_path.string() + ".new")
    , m_at(BEGINNING)
{
    m_file = open(m_fresh.c_str(), O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (m_file < 0) failed(m_fresh.string() + " can't be written");
    std::array<std::uint8_t, BEGINNING> head{};
    std::ranges::copy(SIGNATURE, head.begin());
    std::memcpy(head.data() + SIGNATURE.size(), &VERSION, sizeof(VERSION));
    try { writeAt(m_file, 0, head.data(), head.size()); }
    catch (...)
    {
        close(m_file);
        unlink(m_fresh.c_str());
        throw;
    }
}

RegionWriter::~RegionWriter()
{
    if (m_file < 0) return;
    close(m_file);
    unlink(m_fresh.c_str());
}

void RegionWriter::add(const RegionPart& part)
{
    if (m_entries.contains(part.key)) throw std::logic_error("The region already has a part " + part.key.text());
    m_at = RegionFile::append(m_file, m_at, part, m_entries);
}

void RegionWriter::finish()
{
    RegionFile::conclude(m_file, m_at, m_entries, 1);
    RegionFile(m_fresh).check();
    if (fs::exists(m_path)) throw std::runtime_error("There is already a file " + m_path.string());
    fs::rename(m_fresh, m_path);
    close(m_file);
    m_file = -1;
}
