#include "CommandLine.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

#include <tier1/strtools.h>

namespace
{
    constexpr const char* kDiscardedRestartParameters[] = {
        "-sw",
        "-startwindowed",
        "-windowed",
        "-window",
        "-full",
        "-fullscreen",
        "-soft",
        "-software",
        "-gl",
        "-w",
        "-width",
        "-h",
        "-height",
        "+connect",
    };

    bool IsParameter(std::string_view argument)
    {
        return (argument.starts_with('-') || argument.starts_with('+')) && argument.find_first_of(" \t\r\n\v\f") == std::string_view::npos;
    }

    template <class Char>
    std::string_view ReadArgument(Char*& argument)
    {
        const char* begin = argument;
        bool quoted = false;
        bool escaped = false;
        while (*argument && (quoted || !V_isspace(*argument)))
        {
            if (*argument == '"' && !escaped)
            {
                quoted = !quoted;
            }

            escaped = *argument == '\\' && !escaped;
            ++argument;
        }

        std::string_view text(begin, argument - begin);
        while (V_isspace(*argument))
        {
            ++argument;
        }

        if (text.size() >= 2 && text.front() == '"' && text.back() == '"')
        {
            text = text.substr(1, text.size() - 2);
        }

        return text;
    }

    template <class Char>
    Char* FindParameter(Char* argument, const char* parameter)
    {
        while (*argument)
        {
            Char* start = argument;
            if (ReadArgument(argument) == parameter)
            {
                return start;
            }
        }

        return nullptr;
    }
} // namespace

CCommandLine::CCommandLine()
{
}

CCommandLine::~CCommandLine()
{
    delete[] m_pszCmdLine;
}

void CCommandLine::CreateCmdLine(const char* commandline)
{
    assert(commandline != nullptr);

    std::string szFull;
    const char* pszSource = commandline;
    bool allowAtSign = true;

    while (*pszSource)
    {
        if (allowAtSign && *pszSource == '@')
        {
            ++pszSource;

            //Get the complete name.
            const char* pszEnd = strchr(pszSource, ' ');
            const size_t uiFileNameLength = pszEnd ? (size_t)(pszEnd - pszSource) : strlen(pszSource);

            std::string szFileName(pszSource, uiFileNameLength);
            pszSource += uiFileNameLength;

            //Try to open it, if successful, read all options and add them.
            FILE* pParamFile = fopen(szFileName.c_str(), "r");
            if (pParamFile != nullptr)
            {
                char szLine[1024];
                while (fgets(szLine, sizeof(szLine), pParamFile))
                {
                    const size_t uiLength = strlen(szLine);
                    //Overwrite the newline with a whitespace.
                    if (uiLength > 0 && szLine[uiLength - 1] == '\n')
                        szLine[uiLength - 1] = ' ';

                    szFull += szLine;
                }

                fclose(pParamFile);
            }
            else
            {
                printf("Parameter file '%s' not found, skipping...", szFileName.c_str());
            }

            allowAtSign = false;
            continue;
        }

        szFull += *pszSource;
        allowAtSign = V_isspace(*pszSource);
        ++pszSource;
    }

    const size_t iLen = szFull.size() + 1;
    char* result = new char[iLen];
    snprintf(result, iLen, "%s", szFull.c_str());

    delete[] m_pszCmdLine;
    m_pszCmdLine = result;
}

void CCommandLine::CreateCmdLine(int argc, char** argv)
{
    char szFull[4096] = {};

    char* pszDest = szFull;

    for (int i = 0; i < argc; ++i)
    {
        //Add quotes around arguments with spaces.
        if (strchr(argv[i], ' '))
        {
            *pszDest++ = '"';

            strncat(pszDest, argv[i], (sizeof(szFull) - 1) - (pszDest - szFull));
            pszDest += strlen(argv[i]);

            *pszDest++ = '"';
        }
        else
        {
            strncat(pszDest, argv[i], (sizeof(szFull) - 1) - (pszDest - szFull));
            pszDest += strlen(argv[i]);
        }
    }

    *pszDest = '\0';

    CreateCmdLine(szFull);
}

const char* CCommandLine::GetCmdLine() const
{
    return m_pszCmdLine;
}

std::optional<std::string_view> CCommandLine::FindParameterValue(const char* parameter) const
{
    char* argument = m_pszCmdLine ? FindParameter(m_pszCmdLine, parameter) : nullptr;
    if (!argument)
    {
        return std::nullopt;
    }

    ReadArgument(argument);
    std::string_view value = ReadArgument(argument);
    return IsParameter(value) ? std::string_view{} : value;
}

const char* CCommandLine::CheckParm(const char* psz, const char** ppszValue) const
{
    if (!m_pszCmdLine)
        return nullptr;

    static char sz[128];

    char* result = strstr(m_pszCmdLine, psz);

    if (result && ppszValue)
    {
        *ppszValue = nullptr;

        char* pszParmStart = result;

        if (*pszParmStart && *pszParmStart != ' ')
        {
            do
            {
                ++pszParmStart;
            } while (*pszParmStart != ' ' && *pszParmStart);
        }

        ++pszParmStart;

        int i;

        for (i = 0; i < (sizeof(sz) - 1) && *pszParmStart && *pszParmStart != ' '; ++i, ++pszParmStart)
        {
            sz[i] = *pszParmStart;
        }

        sz[i] = '\0';

        *ppszValue = sz;
    }

    return result;
}

void CCommandLine::RemoveParm(const char* parameter)
{
    if (!m_pszCmdLine || !parameter || !*parameter)
    {
        return;
    }

    char* argument = m_pszCmdLine;
    while ((argument = FindParameter(argument, parameter)) != nullptr)
    {
        char* next = argument;
        ReadArgument(next);
        while (*next)
        {
            char* after = next;
            if (IsParameter(ReadArgument(after)))
            {
                break;
            }
            next = after;
        }

        if (!*next)
        {
            while (argument > m_pszCmdLine && V_isspace(argument[-1]))
            {
                --argument;
            }
        }

        memmove(argument, next, strlen(next) + 1);
    }
}

void CCommandLine::AppendParm(const char* pszParm, const char* pszValues)
{
    const size_t uiParmNameLength = strlen(pszParm);
    size_t uiParmLength = uiParmNameLength;

    if (pszValues)
        uiParmLength += strlen(pszValues) + 1;

    if (m_pszCmdLine)
    {
        //Remove any old data for this parameter.
        RemoveParm(pszParm);

        const size_t uiNewLength = uiParmLength + strlen(m_pszCmdLine) + 3; //+ 3 Because whitespace before parm name, between name & values, null terminator.

        char* pszNewCmdLine = new char[uiNewLength];

        if (pszValues)
        {
            snprintf(pszNewCmdLine, uiNewLength, "%s %s %s", m_pszCmdLine, pszParm, pszValues);
        }
        else
        {
            snprintf(pszNewCmdLine, uiNewLength, "%s %s", m_pszCmdLine, pszParm);
        }

        delete[] m_pszCmdLine;
        m_pszCmdLine = pszNewCmdLine;
    }
    else
    {
        int iLen = uiParmLength + 1;
        m_pszCmdLine = new char[iLen];

        snprintf(m_pszCmdLine, iLen, "%s", pszParm);

        if (pszValues)
        {
            m_pszCmdLine[uiParmNameLength] = ' ';
            m_pszCmdLine[uiParmNameLength + 1] = '\0';
            strcat(m_pszCmdLine, pszValues);
        }
    }
}

void CCommandLine::SetParm(const char* pszParm, const char* pszValues)
{
    //TODO: also called by AppendParm, remove? - Solokiller
    RemoveParm(pszParm);
    AppendParm(pszParm, pszValues);
}

void CCommandLine::SetParm(const char* pszParm, int iValue)
{
    char buf[64];

    snprintf(buf, sizeof(buf), "%d", iValue);

    SetParm(pszParm, buf);
}

void CCommandLine::ApplyRestartArguments(const char* cmd_line)
{
    for (const char* parameter : kDiscardedRestartParameters)
    {
        RemoveParm(parameter);
    }

    if (FindParameter(cmd_line, "-game"))
    {
        RemoveParm("-game");
    }

    if (FindParameter(cmd_line, "+load"))
    {
        RemoveParm("+load");
    }

    SetParm("-novid", nullptr);

    AppendParm(cmd_line, nullptr);
}
