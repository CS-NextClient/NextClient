#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace connect_link
{
    inline constexpr char kReceiverEndpoint[] = "NextClientConnectLink";
    using AcceptConnectAddress = std::function<bool(std::string)>;

    class ConnectReceiver
    {
    private:
        struct Impl;

        std::unique_ptr<Impl> impl_;

    public:
        ConnectReceiver();
        ConnectReceiver(const ConnectReceiver&) = delete;
        ConnectReceiver& operator=(const ConnectReceiver&) = delete;
        ~ConnectReceiver();

        bool Start(AcceptConnectAddress accept_address, std::string_view endpoint = kReceiverEndpoint);
        void Poll();
        void Stop();
    };

    bool SendToRunningClient(std::string_view address, std::string_view endpoint = kReceiverEndpoint);
} // namespace connect_link
