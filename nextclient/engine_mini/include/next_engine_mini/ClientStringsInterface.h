#pragma once

#include <cstdint>

#include <tier1/interface.h>

class ClientStringsInterface : public IBaseInterface
{
public:
    // The returned string is owned by the connection. Copy it before the next message.
    virtual const char* Find(uint16_t id) const = 0;
};

#define CLIENT_STRINGS_INTERFACE_VERSION "ClientStrings001"
