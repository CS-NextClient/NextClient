#include <connect_link/url_protocol_registry.h>

#include <shlobj.h>

namespace
{
    LSTATUS SetRegistryString(const std::wstring& key, const wchar_t* name, const std::wstring& value, bool& changed)
    {
        std::wstring current(value.size() + 1, L'\0');
        DWORD size = static_cast<DWORD>(current.size() * sizeof(wchar_t));
        DWORD current_size = size;
        LSTATUS status = RegGetValueW(HKEY_CURRENT_USER, key.c_str(), name, RRF_RT_REG_SZ, nullptr, current.data(), &current_size);
        if (status == ERROR_SUCCESS && current_size == size && current.compare(0, value.size(), value) == 0)
        {
            return ERROR_SUCCESS;
        }

        status = RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_SZ, value.c_str(), size);
        if (status == ERROR_SUCCESS)
        {
            changed = true;
        }

        return status;
    }
} // namespace

LSTATUS connect_link::RegisterUrlProtocol(
    const std::wstring& scheme,
    const std::wstring& description,
    const std::wstring& command,
    const std::wstring& icon,
    const std::wstring& application_name
)
{
    std::wstring key = L"Software\\Classes\\" + scheme;
    bool changed = false;
    LSTATUS status = SetRegistryString(key + L"\\shell\\open\\command", nullptr, command, changed);
    if (status == ERROR_SUCCESS)
    {
        status = SetRegistryString(key, nullptr, description, changed);
    }
    if (status == ERROR_SUCCESS)
    {
        status = SetRegistryString(key, L"URL Protocol", L"", changed);
    }
    if (status == ERROR_SUCCESS && !icon.empty())
    {
        status = SetRegistryString(key + L"\\DefaultIcon", nullptr, icon, changed);
    }
    if (status == ERROR_SUCCESS && !application_name.empty())
    {
        status = SetRegistryString(key + L"\\Application", L"ApplicationName", application_name, changed);
    }
    if (changed)
    {
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    }

    return status;
}
