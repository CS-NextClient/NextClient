#pragma once

#include <string>

#include <Windows.h>

namespace connect_link
{
    LSTATUS RegisterUrlProtocol(
        const std::wstring& scheme,
        const std::wstring& description,
        const std::wstring& command,
        const std::wstring& icon = {},
        const std::wstring& application_name = {}
    );
} // namespace connect_link
