#include <connect_link/ConnectReceiver.h>

#include <string>
#include <utility>

#include <Windows.h>

#include <connect_link/connect_link.h>

namespace
{
    constexpr ULONG_PTR kConnectMessage = 0x4E434C4B;
    constexpr UINT kSendTimeoutMs = 5000;
} // namespace

namespace connect_link
{
    struct ConnectReceiver::Impl
    {
        std::wstring class_name;
        HINSTANCE module{};
        HWND window{};
        AcceptConnectAddress accept_address;
        bool registered{};

        ~Impl()
        {
            accept_address = nullptr;
            if (window != nullptr)
            {
                DestroyWindow(window);
            }
            if (registered)
            {
                UnregisterClassW(class_name.c_str(), module);
            }
        }

        static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
    };

    ConnectReceiver::ConnectReceiver() = default;
    ConnectReceiver::~ConnectReceiver() = default;

    bool ConnectReceiver::Start(AcceptConnectAddress accept_address, std::string_view endpoint)
    {
        if (impl_)
        {
            return true;
        }

        auto impl = std::make_unique<Impl>();
        impl->class_name.assign(endpoint.begin(), endpoint.end());
        impl->module = GetModuleHandleW(nullptr);
        impl->accept_address = std::move(accept_address);

        WNDCLASSW window_class{};
        window_class.lpfnWndProc = Impl::WindowProc;
        window_class.hInstance = impl->module;
        window_class.lpszClassName = impl->class_name.c_str();
        if (RegisterClassW(&window_class) == 0)
        {
            return false;
        }

        impl->registered = true;
        impl->window = CreateWindowExW(0, impl->class_name.c_str(), L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, impl->module, impl.get());
        if (impl->window == nullptr)
        {
            return false;
        }

        impl_ = std::move(impl);
        return true;
    }

    void ConnectReceiver::Poll() {}

    void ConnectReceiver::Stop()
    {
        impl_.reset();
    }

    LRESULT CALLBACK ConnectReceiver::Impl::WindowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
    {
        if (message == WM_NCCREATE)
        {
            const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        if (message != WM_COPYDATA)
        {
            return DefWindowProcW(hwnd, message, wparam, lparam);
        }

        const auto* receiver = reinterpret_cast<const Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        const auto* payload = reinterpret_cast<const COPYDATASTRUCT*>(lparam);
        if (receiver == nullptr || !receiver->accept_address || payload == nullptr || payload->dwData != kConnectMessage ||
            payload->lpData == nullptr || payload->cbData == 0 || payload->cbData > kMaxAddressLength)
        {
            return FALSE;
        }

        std::string_view address(static_cast<const char*>(payload->lpData), payload->cbData);
        std::optional<std::string> normalized = NormalizeAddress(address);
        return normalized && receiver->accept_address(std::move(*normalized));
    }

    bool SendToRunningClient(std::string_view address, std::string_view endpoint)
    {
        if (address.empty() || address.size() > kMaxAddressLength)
        {
            return false;
        }

        std::wstring class_name(endpoint.begin(), endpoint.end());
        HWND target = FindWindowExW(HWND_MESSAGE, nullptr, class_name.c_str(), nullptr);
        if (target == nullptr)
        {
            return false;
        }

        COPYDATASTRUCT payload{kConnectMessage, static_cast<DWORD>(address.size()), const_cast<char*>(address.data())};
        DWORD_PTR accepted = 0;
        LRESULT sent = SendMessageTimeoutW(
            target,
            WM_COPYDATA,
            0,
            reinterpret_cast<LPARAM>(&payload),
            SMTO_ABORTIFHUNG | SMTO_BLOCK | SMTO_ERRORONEXIT,
            kSendTimeoutMs,
            &accepted
        );
        return sent != 0 && accepted != 0;
    }
} // namespace connect_link
