#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "RadarMapLayers.h"

class RadarLayerDiskCache
{
private:
    std::filesystem::path path_;
    std::string key_;

public:
    RadarLayerDiskCache(
        const std::filesystem::path& directory,
        const RadarMapGeometry& geometry,
        const std::optional<RadarLayerOverrides>& overrides,
        const taskcoro::CancellationToken& cancellation
    );

    bool Load(
        RadarMapLayers& map,
        RadarMapGeometry& geometry,
        const std::optional<RadarLayerOverrides>& overrides,
        const taskcoro::CancellationToken& cancellation
    ) const;
    void Save(const RadarMapLayers& map, const taskcoro::CancellationToken& cancellation) const;

    static std::filesystem::path Directory(const char* game_directory);
};
