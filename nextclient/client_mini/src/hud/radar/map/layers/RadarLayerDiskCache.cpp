#include "RadarLayerDiskCache.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <span>
#include <tuple>
#include <type_traits>
#include <unordered_set>

#include <data_encoding/sha256.h>
#include <taskcoro/CancellationToken.h>
#include <zlib.h>

namespace
{
    namespace fs = std::filesystem;

    // Bump when either the serialized fields or the layer generation rules change.
    constexpr uint32_t kVersion = 1;
    constexpr size_t kMaxEntryBytes = 32 * 1024 * 1024;
    constexpr size_t kCacheBudget = 256 * 1024 * 1024;
    constexpr size_t kDigestLength = 64;
    constexpr size_t kMaxLayers = 4096;
    constexpr float kMaxSupportSpan = 64.0f;
    constexpr float kMaxCoordinate = 1048576.0f;

    static_assert(sizeof(RadarMapVertex) == 7 * sizeof(float));
    static_assert(sizeof(RadarCollisionNode) == 3 * sizeof(int));
    static_assert(sizeof(RadarCollisionPlane) == 4 * sizeof(float));

    struct InvalidEntry
    {};

    class Writer
    {
    private:
        std::string bytes_;
        const taskcoro::CancellationToken& cancellation_;

    public:
        explicit Writer(const taskcoro::CancellationToken& cancellation) :
            cancellation_(cancellation)
        {}

        const std::string& get_bytes() const
        {
            return bytes_;
        }

        template <class T>
        void Value(const T& value)
        {
            Append(&value, 1);
        }

        void Value(bool value)
        {
            Value(uint8_t(value));
        }

        template <class T>
        void Array(const T& values)
        {
            Value(uint32_t(values.size()));
            Append(values.data(), values.size());
        }

        template <class T, class Func>
        void Sequence(const std::vector<T>& values, Func item)
        {
            Value(uint32_t(values.size()));

            for (const T& value : values)
            {
                item(value);
            }
        }

    private:
        template <class T>
        void Append(const T* data, size_t count)
        {
            static_assert(std::is_trivially_copyable_v<T>);

            if (count > (kMaxEntryBytes - bytes_.size()) / sizeof(T) || cancellation_.IsCanceled())
            {
                throw InvalidEntry{};
            }

            if (count)
            {
                bytes_.append(reinterpret_cast<const char*>(data), count * sizeof(T));
            }
        }
    };

    class Reader
    {
    private:
        std::span<const char> remaining_;
        size_t budget_ = kMaxEntryBytes * 2;
        const taskcoro::CancellationToken& cancellation_;

    public:
        Reader(std::span<const char> bytes, const taskcoro::CancellationToken& cancellation) :
            remaining_(bytes),
            cancellation_(cancellation)
        {}

        bool is_empty() const
        {
            return remaining_.empty();
        }

        template <class T>
        void Value(T& value)
        {
            Read(&value, 1);
        }

        void Value(bool& value)
        {
            uint8_t flag;
            Value(flag);

            if (flag > 1)
            {
                throw InvalidEntry{};
            }

            value = flag != 0;
        }

        template <class T>
        void Array(T& values)
        {
            Resize(values);
            Read(values.data(), values.size());
        }

        template <class T, class Func>
        void Sequence(std::vector<T>& values, Func item)
        {
            Resize(values);

            for (T& value : values)
            {
                item(value);
            }
        }

    private:
        template <class T>
        void Resize(T& values)
        {
            uint32_t count;
            Value(count);

            if (count > remaining_.size() || count > budget_ / sizeof(typename T::value_type))
            {
                throw InvalidEntry{};
            }

            budget_ -= count * sizeof(typename T::value_type);
            values.resize(count);
        }

        template <class T>
        void Read(T* data, size_t count)
        {
            static_assert(std::is_trivially_copyable_v<T>);

            if (count > remaining_.size() / sizeof(T) || cancellation_.IsCanceled())
            {
                throw InvalidEntry{};
            }

            if (count)
            {
                std::memcpy(data, remaining_.data(), count * sizeof(T));
                remaining_ = remaining_.subspan(count * sizeof(T));
            }
        }
    };

    void Surface(auto& archive, auto& surface)
    {
        archive.Value(surface.surface_id);
        archive.Value(surface.normal);
        archive.Value(surface.sky);
        archive.Value(surface.tiled);
        archive.Value(surface.platform);
        archive.Array(surface.vertices);
    }

    void Layout(auto& archive, auto& layout)
    {
        archive.Sequence(layout.layers, [&](auto& layer) {
            archive.Value(layer.id);
            archive.Array(layer.name);
            archive.Value(layer.height);
            archive.Value(layer.area);
        });
        archive.Sequence(layout.supports, [&](auto& support) {
            Surface(archive, support.surface);
            archive.Value(support.layer);
            archive.Value(support.automatic_layer);
        });

        auto& analysis = layout.analysis;
        archive.Value(analysis.overlap_area_threshold);
        archive.Value(analysis.largest_overlap_area);
        archive.Value(analysis.significant_overlap_regions);
        archive.Sequence(analysis.layers, [&](auto& group) {
            archive.Value(group.layer);
            archive.Value(group.area);
            archive.Value(group.bounds);
            archive.Value(group.min_height);
            archive.Value(group.max_height);
            archive.Sequence(group.reasons, [&](auto& reason) { archive.Array(reason); });
        });
        archive.Sequence(analysis.transitions, [&](auto& transition) {
            archive.Value(transition.lower);
            archive.Value(transition.upper);
            archive.Value(transition.height);
            archive.Array(transition.surface_ids);
            archive.Value(transition.height_span);
        });
        archive.Sequence(analysis.manual_conflicts, [&](auto& conflict) { archive.Array(conflict); });

        auto& reachability = analysis.reachability;
        archive.Value(reachability.available);
        archive.Value(reachability.regions);
        archive.Value(reachability.connected_regions);
        archive.Value(reachability.valid_entry_points);
        archive.Array(reachability.excluded_surfaces);
        archive.Array(reachability.reason);
    }

    void Meshes(auto& archive, auto& meshes)
    {
        archive.Sequence(meshes, [&](auto& mesh) { archive.Sequence(mesh, [&](auto& surface) { Surface(archive, surface); }); });
    }

    std::string CacheKey(
        const RadarMapGeometry& geometry,
        const std::optional<RadarLayerOverrides>& overrides,
        const taskcoro::CancellationToken& cancellation
    )
    {
        Writer writer(cancellation);
        writer.Value(kVersion);
        writer.Value(geometry.bounds);
        writer.Value(geometry.crouch_bounds);
        writer.Array(geometry.entry_points);
        writer.Sequence(geometry.collision_hulls, [&](const RadarCollisionHull& hull) {
            writer.Value(hull.root);
            writer.Value(hull.offset);
            writer.Array(hull.planes);
            writer.Array(hull.nodes);
        });
        writer.Sequence(geometry.surfaces, [&](const RadarMapSurface& surface) { Surface(writer, surface); });
        writer.Sequence(geometry.platforms, [&](const RadarMapSurface& surface) { Surface(writer, surface); });
        writer.Value(overrides.has_value());

        if (overrides)
        {
            writer.Sequence(overrides->layers, [&](const RadarLayerOverride& layer) {
                writer.Array(layer.name);
                writer.Value(layer.min_z);
                writer.Value(layer.max_z);
            });
            writer.Sequence(overrides->regions, [&](const RadarLayerRegion& region) {
                writer.Array(region.layer);
                writer.Value(region.bounds);
            });
            writer.Array(overrides->hides);
        }

        return sha256_hex(writer.get_bytes());
    }

    bool IsValidSurface(const RadarMapSurface& surface, const std::unordered_set<int>& sources)
    {
        if (!sources.contains(surface.surface_id) || surface.vertices.size() < 3 || !std::isfinite(surface.normal.LengthSqr()))
        {
            return false;
        }

        return std::all_of(surface.vertices.begin(), surface.vertices.end(), [](const RadarMapVertex& vertex) {
            return std::abs(vertex.pos.x) <= kMaxCoordinate && std::abs(vertex.pos.y) <= kMaxCoordinate &&
                   std::abs(vertex.pos.z) <= kMaxCoordinate && std::isfinite(vertex.uv.x) && std::isfinite(vertex.uv.y) &&
                   std::isfinite(vertex.lightmap_uv.x) && std::isfinite(vertex.lightmap_uv.y);
        });
    }

    void ReadLayout(Reader& reader, RadarLayerLayout& layout, const std::unordered_set<int>& sources)
    {
        Layout(reader, layout);
        size_t count = layout.layers.size();

        if (!count || count > kMaxLayers || layout.analysis.layers.size() != count || layout.supports.empty())
        {
            throw InvalidEntry{};
        }

        for (size_t i = 0; i < count; i++)
        {
            if (layout.layers[i].id != (int)i || layout.analysis.layers[i].layer != (int)i)
            {
                throw InvalidEntry{};
            }
        }

        for (const RadarLayerTransition& transition : layout.analysis.transitions)
        {
            if ((size_t)transition.lower >= count || (size_t)transition.upper >= count)
            {
                throw InvalidEntry{};
            }
        }

        for (const RadarLayerSupport& support : layout.supports)
        {
            if ((size_t)support.layer >= count || support.automatic_layer < -1 || support.automatic_layer >= (int)count ||
                !IsValidSurface(support.surface, sources) || !(support.surface.normal.z >= kMapSupportNormalZ))
            {
                throw InvalidEntry{};
            }

            // Supports are clipped to individual grid cells before indexing.
            const ncl_math::Vector3& origin = support.surface.vertices.front().pos;
            for (const RadarMapVertex& vertex : support.surface.vertices)
            {
                if (std::abs(vertex.pos.x - origin.x) > kMaxSupportSpan || std::abs(vertex.pos.y - origin.y) > kMaxSupportSpan)
                {
                    throw InvalidEntry{};
                }
            }
        }

        layout.analysis.status = RadarMapStatus::Ready;
    }

    std::string ReadFile(const fs::path& path)
    {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        std::streamoff size = file.tellg();

        if (size <= (std::streamoff)sizeof(uint32_t) || size > (std::streamoff)kMaxEntryBytes)
        {
            throw InvalidEntry{};
        }

        file.seekg(0);
        uint32_t length;

        if (!file.read(reinterpret_cast<char*>(&length), sizeof(length)) || !length || length > kMaxEntryBytes)
        {
            throw InvalidEntry{};
        }

        std::vector<Bytef> compressed((size_t)size - sizeof(length));

        if (!file.read(reinterpret_cast<char*>(compressed.data()), compressed.size()))
        {
            throw InvalidEntry{};
        }

        std::string bytes(length, '\0');
        uLongf output_size = length;
        uLong input_size = (uLong)compressed.size();

        if (uncompress2(reinterpret_cast<Bytef*>(bytes.data()), &output_size, compressed.data(), &input_size) != Z_OK ||
            output_size != length || input_size != compressed.size())
        {
            throw InvalidEntry{};
        }

        return bytes;
    }

    bool IsCacheFileName(const fs::path& path)
    {
        if (path.extension() != ".radar")
        {
            return false;
        }

        fs::path::string_type stem = path.stem().native();
        if (stem.size() != kDigestLength)
        {
            return false;
        }

        return std::all_of(stem.begin(), stem.end(), [](fs::path::value_type c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        });
    }

    void TrimDirectory(const fs::path& directory)
    {
        std::vector<std::tuple<fs::file_time_type, fs::path, uintmax_t>> entries;
        uintmax_t total = 0;

        for (const fs::directory_entry& entry : fs::directory_iterator(directory))
        {
            std::error_code error;
            if (!IsCacheFileName(entry.path()) || !fs::is_regular_file(entry.symlink_status(error)))
            {
                continue;
            }

            fs::file_time_type modified = entry.last_write_time(error);
            if (error)
            {
                continue;
            }

            uintmax_t size = entry.file_size(error);
            if (!error)
            {
                entries.emplace_back(modified, entry.path(), size);
                total += size;
            }
        }

        if (total <= kCacheBudget)
        {
            return;
        }

        std::sort(entries.begin(), entries.end());

        for (const auto& [modified, path, size] : entries)
        {
            std::error_code error;
            if (fs::remove(path, error))
            {
                total -= size;
            }

            if (total <= kCacheBudget)
            {
                break;
            }
        }
    }
} // namespace

RadarLayerDiskCache::RadarLayerDiskCache(
    const std::filesystem::path& directory,
    const RadarMapGeometry& geometry,
    const std::optional<RadarLayerOverrides>& overrides,
    const taskcoro::CancellationToken& cancellation
)
{
    if (!directory.empty() && !cancellation.IsCanceled())
    {
        try
        {
            key_ = CacheKey(geometry, overrides, cancellation);
            path_ = directory / (key_ + ".radar");
        }
        catch (...)
        {
            path_.clear();
        }
    }
}

bool RadarLayerDiskCache::Load(
    RadarMapLayers& map,
    RadarMapGeometry& geometry,
    const std::optional<RadarLayerOverrides>& overrides,
    const taskcoro::CancellationToken& cancellation
) const
{
    if (path_.empty() || cancellation.IsCanceled())
    {
        return false;
    }

    try
    {
        std::string bytes = ReadFile(path_);
        Reader reader(bytes, cancellation);
        std::string key;
        reader.Array(key);

        if (key != key_)
        {
            return false;
        }

        std::unordered_set<int> sources;
        sources.reserve(geometry.surfaces.size() + geometry.platforms.size());

        for (const RadarMapSurface& surface : geometry.surfaces)
        {
            sources.insert(surface.surface_id);
        }

        RadarMapLayers restored;
        auto automatic = std::make_shared<RadarAutomaticLayout>();
        ReadLayout(reader, automatic->layout, sources);
        restored.automatic_ = automatic;

        if (overrides)
        {
            restored.overrides_ = *overrides;

            if (!overrides->layers.empty())
            {
                ReadLayout(reader, restored.corrected_layout_.emplace(), sources);
            }
        }

        size_t count = restored.get_layers().size();
        reader.Array(restored.override_ids_);

        if (restored.override_ids_.size() != restored.overrides_.layers.size() ||
            std::any_of(restored.override_ids_.begin(), restored.override_ids_.end(), [count](int id) {
                return id < -1 || id >= (int)count;
            }))
        {
            return false;
        }

        reader.Value(restored.bounds_);
        Meshes(reader, restored.meshes_);

        const ncl_math::Aabb2& bounds = restored.bounds_;
        if (!reader.is_empty() || restored.meshes_.size() != count || !(bounds.min.x <= bounds.max.x && bounds.min.y <= bounds.max.y) ||
            !std::isfinite(bounds.min.LengthSqr()) || !std::isfinite(bounds.max.LengthSqr()))
        {
            return false;
        }

        for (const RadarMapSurface& surface : geometry.platforms)
        {
            sources.insert(surface.surface_id);
        }

        for (const auto& mesh : restored.meshes_)
        {
            for (const RadarMapSurface& surface : mesh)
            {
                if (!IsValidSurface(surface, sources))
                {
                    return false;
                }
            }
        }

        restored.RebuildIndex(&cancellation);

        if (cancellation.IsCanceled())
        {
            return false;
        }

        std::error_code error;
        fs::last_write_time(path_, fs::file_time_type::clock::now(), error);
        automatic->geometry = std::move(geometry);
        map = std::move(restored);

        return true;
    }
    catch (...)
    {
        return false;
    }
}

void RadarLayerDiskCache::Save(const RadarMapLayers& map, const taskcoro::CancellationToken& cancellation) const
{
    if (path_.empty() || cancellation.IsCanceled() || map.get_analysis().status != RadarMapStatus::Ready)
    {
        return;
    }

    fs::path temporary;

    try
    {
        Writer writer(cancellation);
        writer.Array(key_);
        Layout(writer, map.automatic_->layout);

        if (map.corrected_layout_)
        {
            Layout(writer, *map.corrected_layout_);
        }

        writer.Array(map.override_ids_);
        writer.Value(map.bounds_);
        Meshes(writer, map.meshes_);

        const std::string& bytes = writer.get_bytes();
        uint32_t length = (uint32_t)bytes.size();
        uLongf size = compressBound(length);
        std::vector<Bytef> compressed(size);

        if (compress2(compressed.data(), &size, reinterpret_cast<const Bytef*>(bytes.data()), length, Z_BEST_SPEED) != Z_OK ||
            size > kMaxEntryBytes - sizeof(length) || cancellation.IsCanceled())
        {
            return;
        }

        fs::create_directories(path_.parent_path());
        temporary = path_;
        temporary += "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp";
        std::ofstream file(temporary, std::ios::binary);
        file.exceptions(std::ios::failbit | std::ios::badbit);
        file.write(reinterpret_cast<const char*>(&length), sizeof(length));
        file.write(reinterpret_cast<const char*>(compressed.data()), size);
        file.close();

        if (!cancellation.IsCanceled())
        {
            fs::rename(temporary, path_);
            temporary.clear();
            TrimDirectory(path_.parent_path());
            return;
        }
    }
    catch (...)
    {}

    if (!temporary.empty())
    {
        std::error_code error;
        fs::remove(temporary, error);
    }
}

std::filesystem::path RadarLayerDiskCache::Directory(const char* game_directory)
{
    if (!game_directory || !*game_directory)
    {
        return {};
    }

    try
    {
        return fs::absolute(fs::path(game_directory) / "cache" / "radar");
    }
    catch (const fs::filesystem_error&)
    {
        return {};
    }
}
