#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace connect_link
{
    enum class AddressFormat
    {
        HostWithOptionalPort,
        Ipv4WithPort,
    };

    using QueueClientCommand = std::function<int(const char* command)>;

    inline constexpr wchar_t kLaunchSwitch[] = L"-nextclient-link";
    inline constexpr std::size_t kMaxAddressLength = 127; // GoldSrc reserves the last byte for the terminator.

    std::optional<std::wstring_view> FindLaunchUrl(std::wstring_view arguments);
    std::optional<std::string> ParseConnectUrl(std::wstring_view url);
    std::optional<std::string> NormalizeAddress(std::string_view address, AddressFormat format = AddressFormat::HostWithOptionalPort);
    bool QueueConnect(std::string_view address, const QueueClientCommand& queue, AddressFormat format = AddressFormat::HostWithOptionalPort);
} // namespace connect_link
