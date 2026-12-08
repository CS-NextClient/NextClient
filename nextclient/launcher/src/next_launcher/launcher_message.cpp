#include "launcher_message.h"

#include <fstream>
#include <iomanip>
#include <iterator>
#include <memory>
#include <sstream>

#include <SDL_stdinc.h>

namespace next_launcher
{
    std::string LoadLauncherMessage(
        const std::filesystem::path& resource_directory,
        std::string_view language,
        const LauncherMessage& message
    )
    {
        if (language.empty() || language.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != std::string_view::npos)
        {
            return message.fallback;
        }

        std::filesystem::path path = resource_directory / ("nextclient_" + std::string(language) + ".txt");
        std::ifstream file(path, std::ios::binary);
        std::string bytes{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        if (!bytes.starts_with("\xff\xfe") || bytes.size() % 2 != 0)
        {
            return message.fallback;
        }

        bytes.append(2, '\0');

        // Launcher dialogs can appear before VGUI initializes its localization table.
        std::unique_ptr<char, decltype(&SDL_free)> utf8(SDL_iconv_string("UTF-8", "UTF-16LE", bytes.data(), bytes.size()), SDL_free);
        if (!utf8)
        {
            return message.fallback;
        }

        std::istringstream catalog(utf8.get());
        std::string line;
        while (std::getline(catalog, line))
        {
            std::istringstream entry(line);
            std::string key;
            if (!(entry >> std::quoted(key)) || key != message.token)
            {
                continue;
            }

            std::string value;
            if (entry >> std::quoted(value) && !value.empty())
            {
                return value;
            }
        }

        return message.fallback;
    }
} // namespace next_launcher
