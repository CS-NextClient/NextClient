#include <connect_link/ConnectReceiver.h>

#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>

#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <connect_link/connect_link.h>

namespace
{
    constexpr int kBacklog = 8;
    constexpr timeval kSocketTimeout{5, 0};
    constexpr std::chrono::seconds kPeerReadTimeout{1};
    constexpr char kAccepted = 1;
    constexpr char kSocketName[] = "connect.sock";
    constexpr char kLockName[] = "receiver.lock";
    constexpr int kDirectoryFlags = O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC;

    class Socket
    {
    private:
        int fd_ = -1;

    public:
        Socket() = default;
        explicit Socket(int fd) :
            fd_(fd)
        {}
        Socket(const Socket&) = delete;
        Socket& operator=(const Socket&) = delete;

        ~Socket()
        {
            Reset();
        }

        int get_fd() const
        {
            return fd_;
        }

        bool is_open() const
        {
            return fd_ >= 0;
        }

        int Release()
        {
            return std::exchange(fd_, -1);
        }

        void Reset(int fd = -1)
        {
            int previous = Release();
            if (previous >= 0)
            {
                close(previous);
            }
            fd_ = fd;
        }
    };

    struct SocketAddress
    {
        sockaddr_un address{};
        socklen_t length{};
    };

    bool CheckEntryOwner(const std::string& path, uid_t uid)
    {
        struct stat info{};
        return lstat(path.c_str(), &info) == 0 && info.st_uid == uid;
    }

    int OpenPrivateDirectory(const std::string& path, uid_t uid)
    {
        Socket directory(open(path.c_str(), kDirectoryFlags));
        struct stat info{};
        if (!directory.is_open() || fstat(directory.get_fd(), &info) != 0 || info.st_uid != uid ||
            (info.st_mode & (S_IRWXG | S_IRWXO)) != 0)
        {
            return -1;
        }

        return directory.Release();
    }

    int OpenSocketDirectory(std::string_view endpoint, bool create)
    {
        if (endpoint.empty() ||
            endpoint.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") != std::string_view::npos)
        {
            return -1;
        }

        uid_t uid = geteuid();
        std::string base = "/tmp/nextclient-connect-" + std::to_string(uid) + "-" + std::string(endpoint);
        if (CheckEntryOwner(base, uid))
        {
            return OpenPrivateDirectory(base, uid);
        }

        // A foreign entry can disappear while a receiver still uses a numbered directory.
        std::string prefix = base + ".";
        std::error_code error;
        std::filesystem::directory_iterator it("/tmp", error);
        for (; !error && it != std::filesystem::directory_iterator{}; it.increment(error))
        {
            const std::string& path = it->path().native();
            if (path.starts_with(prefix) && path.size() > prefix.size() &&
                path.find_first_not_of("0123456789", prefix.size()) == std::string::npos && CheckEntryOwner(path, uid))
            {
                return OpenPrivateDirectory(path, uid);
            }
        }
        if (error || !create)
        {
            return -1;
        }

        for (unsigned int slot = 0;; ++slot)
        {
            std::string path = slot == 0 ? base : prefix + std::to_string(slot);
            if (mkdir(path.c_str(), S_IRWXU) == 0)
            {
                return OpenPrivateDirectory(path, uid);
            }
            if (errno != EEXIST)
            {
                return -1;
            }
            if (CheckEntryOwner(path, uid))
            {
                return OpenPrivateDirectory(path, uid);
            }
        }
    }

    SocketAddress MakeSocketAddress(int directory)
    {
        SocketAddress result;
        // Bind and connect through the verified directory descriptor even if the directory entry changes.
        std::string path = "/proc/self/fd/" + std::to_string(directory) + "/" + kSocketName;
        result.address.sun_family = AF_UNIX;
        std::memcpy(result.address.sun_path, path.c_str(), path.size() + 1);
        result.length = static_cast<socklen_t>(offsetof(sockaddr_un, sun_path) + path.size() + 1);
        return result;
    }

    bool CheckSameUser(int socket)
    {
        ucred credentials{};
        socklen_t length = sizeof(credentials);
        return getsockopt(socket, SOL_SOCKET, SO_PEERCRED, &credentials, &length) == 0 && credentials.uid == geteuid();
    }

    bool RemoveStaleSocket(int directory)
    {
        struct stat info{};
        if (fstatat(directory, kSocketName, &info, AT_SYMLINK_NOFOLLOW) != 0)
        {
            return errno == ENOENT;
        }

        return S_ISSOCK(info.st_mode) && unlinkat(directory, kSocketName, 0) == 0;
    }
} // namespace

namespace connect_link
{
    struct ConnectReceiver::Impl
    {
        Socket directory;
        Socket lock;
        Socket listener;
        Socket request;
        bool socket_bound{};
        std::chrono::steady_clock::time_point deadline{};
        AcceptConnectAddress accept_address;

        ~Impl()
        {
            if (socket_bound)
            {
                unlinkat(directory.get_fd(), kSocketName, 0);
            }
        }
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
        impl->directory.Reset(OpenSocketDirectory(endpoint, true));
        int directory = impl->directory.get_fd();
        if (!impl->directory.is_open())
        {
            return false;
        }

        // Keep the lock file and its inode for the next receiver. An exclusive lock makes stale socket removal safe.
        impl->lock.Reset(openat(directory, kLockName, O_CREAT | O_RDONLY | O_NOFOLLOW | O_CLOEXEC, S_IRUSR | S_IWUSR));
        if (!impl->lock.is_open() || flock(impl->lock.get_fd(), LOCK_EX | LOCK_NB) != 0 || !RemoveStaleSocket(directory))
        {
            return false;
        }

        impl->listener.Reset(socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0));
        int listener = impl->listener.get_fd();
        SocketAddress address = MakeSocketAddress(directory);
        if (listener < 0 || bind(listener, reinterpret_cast<const sockaddr*>(&address.address), address.length) != 0)
        {
            return false;
        }

        impl->socket_bound = true;
        if (listen(listener, kBacklog) != 0)
        {
            return false;
        }

        impl->accept_address = std::move(accept_address);
        impl_ = std::move(impl);
        return true;
    }

    void ConnectReceiver::Poll()
    {
        if (!impl_)
        {
            return;
        }

        if (!impl_->request.is_open())
        {
            Socket request(accept4(impl_->listener.get_fd(), nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC));
            if (!request.is_open() || !CheckSameUser(request.get_fd()))
            {
                return;
            }

            impl_->request.Reset(request.Release());
            impl_->deadline = std::chrono::steady_clock::now() + kPeerReadTimeout;
        }

        char buffer[kMaxAddressLength];
        ssize_t length = recv(impl_->request.get_fd(), buffer, sizeof(buffer), MSG_TRUNC);
        if (length < 0 && (errno == EAGAIN || errno == EINTR) && std::chrono::steady_clock::now() < impl_->deadline)
        {
            return;
        }

        Socket request(impl_->request.Release());
        // A packet can remain queued after the launcher times out and closes its socket.
        pollfd peer{request.get_fd(), 0, 0};
        if (poll(&peer, 1, 0) != 0)
        {
            return;
        }

        std::optional<std::string> address;
        if (length > 0 && static_cast<std::size_t>(length) <= sizeof(buffer))
        {
            address = NormalizeAddress(std::string_view(buffer, static_cast<std::size_t>(length)));
        }

        bool accepted = address && impl_->accept_address && impl_->accept_address(std::move(*address));
        char response = accepted ? kAccepted : 0;
        send(request.get_fd(), &response, sizeof(response), MSG_NOSIGNAL);
    }

    void ConnectReceiver::Stop()
    {
        impl_.reset();
    }

    bool SendToRunningClient(std::string_view address, std::string_view endpoint)
    {
        if (address.empty() || address.size() > kMaxAddressLength)
        {
            return false;
        }

        Socket directory(OpenSocketDirectory(endpoint, false));
        if (!directory.is_open())
        {
            return false;
        }

        Socket client(socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0));
        int fd = client.get_fd();
        SocketAddress target = MakeSocketAddress(directory.get_fd());
        if (fd < 0 || setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &kSocketTimeout, sizeof(kSocketTimeout)) != 0 ||
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &kSocketTimeout, sizeof(kSocketTimeout)) != 0 ||
            connect(fd, reinterpret_cast<const sockaddr*>(&target.address), target.length) != 0 || !CheckSameUser(fd))
        {
            return false;
        }

        if (send(fd, address.data(), address.size(), MSG_NOSIGNAL) != static_cast<ssize_t>(address.size()))
        {
            return false;
        }

        char response = 0;
        return recv(fd, &response, sizeof(response), MSG_TRUNC) == static_cast<ssize_t>(sizeof(response)) && response == kAccepted;
    }
} // namespace connect_link
