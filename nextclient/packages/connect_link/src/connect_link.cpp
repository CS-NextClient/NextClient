#include <connect_link/connect_link.h>

#include <charconv>

namespace
{
    constexpr std::wstring_view kScheme = L"nextclient://";
    constexpr std::wstring_view kConnectAction = L"connect/";
    constexpr std::wstring_view kArgumentWhitespace = L" \t";
    constexpr std::string_view kDefaultPort = "27015";
    constexpr std::size_t kMaxLabelLength = 63;
    constexpr std::size_t kMaxNumberLength = 5;
    constexpr unsigned int kMaxIpv4Octet = 255;
    constexpr unsigned int kMaxPort = 65535;

    bool StartsWithIgnoreCase(std::wstring_view value, std::wstring_view prefix)
    {
        if (value.size() < prefix.size())
        {
            return false;
        }

        for (std::size_t i = 0; i < prefix.size(); ++i)
        {
            wchar_t ch = value[i];
            if (ch >= L'A' && ch <= L'Z')
            {
                ch += L'a' - L'A';
            }
            if (ch != prefix[i])
            {
                return false;
            }
        }

        return true;
    }

    std::wstring_view StripQuotes(std::wstring_view value)
    {
        if (value.size() >= 2 && value.front() == L'"' && value.back() == L'"')
        {
            return value.substr(1, value.size() - 2);
        }

        return value;
    }

    bool IsValidHost(std::string_view host)
    {
        // GoldSrc can interpret the numeric prefix of a single-label host as a server list index.
        if (!host.empty() && host.front() >= '0' && host.front() <= '9' && host.find('.') == std::string_view::npos)
        {
            return false;
        }

        while (!host.empty())
        {
            std::size_t dot = host.find('.');
            std::string_view label = host.substr(0, dot);
            if (label.empty() || label.size() > kMaxLabelLength || label.front() == '-' || label.back() == '-')
            {
                return false;
            }

            if (label.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-") != std::string_view::npos)
            {
                return false;
            }

            if (dot == std::string_view::npos)
            {
                return true;
            }
            host.remove_prefix(dot + 1);
        }

        return false;
    }

    bool IsValidNumber(std::string_view text, unsigned int min, unsigned int max)
    {
        if (text.empty() || text.size() > kMaxNumberLength)
        {
            return false;
        }

        unsigned int number = 0;
        const char* end = text.data() + text.size();
        std::from_chars_result result = std::from_chars(text.data(), end, number);
        return result.ec == std::errc{} && result.ptr == end && number >= min && number <= max;
    }

    bool IsValidIpv4(std::string_view host)
    {
        for (int separator = 0; separator < 3; ++separator)
        {
            std::size_t dot = host.find('.');
            if (dot == std::string_view::npos || !IsValidNumber(host.substr(0, dot), 0, kMaxIpv4Octet))
            {
                return false;
            }
            host.remove_prefix(dot + 1);
        }

        return IsValidNumber(host, 0, kMaxIpv4Octet);
    }
} // namespace

namespace connect_link
{
    std::optional<std::wstring_view> FindLaunchUrl(std::wstring_view arguments)
    {
        std::size_t first = arguments.find_first_not_of(kArgumentWhitespace);
        if (first == std::wstring_view::npos)
        {
            return std::nullopt;
        }

        arguments = arguments.substr(first, arguments.find_last_not_of(kArgumentWhitespace) - first + 1);
        std::size_t end = arguments.find_first_of(kArgumentWhitespace);
        if (arguments.substr(0, end) == kLaunchSwitch)
        {
            std::size_t url = arguments.find_first_not_of(kArgumentWhitespace, end);
            return url == std::wstring_view::npos ? std::wstring_view{} : arguments.substr(url);
        }

        std::wstring_view unquoted = arguments;
        if (unquoted.front() == L'"')
        {
            unquoted.remove_prefix(1);
        }
        if (StartsWithIgnoreCase(unquoted, kScheme))
        {
            return arguments;
        }

        return std::nullopt;
    }

    std::optional<std::string> ParseConnectUrl(std::wstring_view url)
    {
        url = StripQuotes(url);
        if (!StartsWithIgnoreCase(url, kScheme))
        {
            return std::nullopt;
        }
        url.remove_prefix(kScheme.size());

        if (!StartsWithIgnoreCase(url, kConnectAction))
        {
            return std::nullopt;
        }
        url.remove_prefix(kConnectAction.size());
        while (url.ends_with(L'/'))
        {
            url.remove_suffix(1);
        }
        if (url.empty() || url.size() > kMaxAddressLength)
        {
            return std::nullopt;
        }

        std::string address;
        address.reserve(url.size());
        for (wchar_t ch : url)
        {
            if (static_cast<unsigned int>(ch) > 0x7f)
            {
                return std::nullopt;
            }
            address.push_back(static_cast<char>(ch));
        }

        return NormalizeAddress(address);
    }

    std::optional<std::string> NormalizeAddress(std::string_view address, AddressFormat format)
    {
        if (address.empty() || address.size() > kMaxAddressLength)
        {
            return std::nullopt;
        }

        bool ipv4_with_port = format == AddressFormat::Ipv4WithPort;
        std::size_t colon = address.find(':');
        if (ipv4_with_port && colon == std::string_view::npos)
        {
            return std::nullopt;
        }

        std::string_view host = address.substr(0, colon);
        std::string_view port = colon == std::string_view::npos ? kDefaultPort : address.substr(colon + 1);
        bool valid_host = ipv4_with_port ? IsValidIpv4(host) : IsValidHost(host);
        unsigned int min_port = ipv4_with_port ? 0u : 1u;
        if (host.size() + 1 + port.size() > kMaxAddressLength || !valid_host || !IsValidNumber(port, min_port, kMaxPort))
        {
            return std::nullopt;
        }

        std::string result(host);
        result += ':';
        result += port;
        return result;
    }

    bool QueueConnect(std::string_view address, const QueueClientCommand& queue, AddressFormat format)
    {
        std::optional<std::string> normalized = NormalizeAddress(address, format);
        if (!normalized)
        {
            return false;
        }

        std::string command = "connect " + *normalized;
        return queue(command.c_str()) != 0;
    }
} // namespace connect_link
