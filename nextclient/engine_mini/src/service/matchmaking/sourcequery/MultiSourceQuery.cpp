#include "MultiSourceQuery.h"

#include <algorithm>
#include <format>
#include <mutex>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include <easylogging++.h>
#include <ncl_perf/profiler.h>
#include <taskcoro/TaskCoro.h>
#include <taskcoro/exceptions/TaskCoroShutdownException.h>

#include "SourceQueryInfo.h"
#include "SourceQueryRules.h"
#include "SourceQueryPlayers.h"
#include "source_query_constants.h"

#ifdef _WIN32
    #include <winsock2.h>
#else
    #include <cerrno>
    #include <sys/ioctl.h>
    #include <sys/select.h>
    #include <unistd.h>
    #define closesocket close
    #define WSAGetLastError() errno
#endif

using namespace std::chrono;
using namespace concurrencpp;
using namespace taskcoro;

namespace
{
    std::mutex g_LogMutex;
    bool g_LoggingEnabled{};
    std::vector<std::string> g_LogMessages;

    template <class... Args>
    void LogQuery(std::format_string<Args...> format, Args&&... args)
    {
        std::scoped_lock lock(g_LogMutex);
        if (g_LoggingEnabled)
        {
            g_LogMessages.push_back(std::format(format, std::forward<Args>(args)...));
        }
    }
} // namespace

void MultiSourceQuery::UpdateLogging(bool enabled)
{
    // Both query workers share the console. Drain their messages on the main thread without holding the lock during output.
    std::vector<std::string> messages;
    {
        std::scoped_lock lock(g_LogMutex);
        g_LoggingEnabled = enabled;
        messages.swap(g_LogMessages);
    }

    if (!enabled)
    {
        return;
    }

    for (const std::string& message : messages)
    {
        LOG(INFO) << "[MultiSourceQuery] " << message;
    }
}

MultiSourceQuery::MultiSourceQuery(int32_t timeout, uint8_t retries) :
    cancellation_token_(CancellationToken::Create()),
    timeout_ms_(timeout),
    retries_(retries)
{
    manual_sync_ctx_ = std::make_shared<SynchronizationContextManual>();
    sync_ctx_ = std::make_shared<SynchronizationContext>(manual_sync_ctx_);

    TaskCoro::RunInNewThread([this]
    {
        NCL_PROFILE_THREAD_NAME("MultiSourceQuery");
        MainLoop();
    });
}

MultiSourceQuery::~MultiSourceQuery()
{
    cancellation_token_->SetCanceled();

    while (!main_loop_done_)
    {
        std::this_thread::yield();
    }
}

result<SQResponseInfo<SQ_INFO>> MultiSourceQuery::GetInfoAsync(netadr_t address)
{
    std::shared_ptr<SynchronizationContext> caller_ctx = SynchronizationContext::Current();

    co_await sync_ctx_->SwitchTo();

    CreateSocketIfNeeded(address.GetType() == NA_BROADCAST);

    auto query = std::make_unique<SourceQueryInfo>(sockets_.back().socket);
    auto response = query->SendInfoQuery(address);
    queries_[address].emplace_back(std::move(query), high_resolution_clock::now());

    SQResponseInfo<SQ_INFO> result = co_await response;

    if (caller_ctx)
    {
        co_await caller_ctx->SwitchTo();
    }

    co_return result;
}

result<SQResponseInfo<SQ_RULES>> MultiSourceQuery::GetRulesAsync(netadr_t address)
{
    std::shared_ptr<SynchronizationContext> caller_ctx = SynchronizationContext::Current();

    co_await sync_ctx_->SwitchTo();

    CreateSocketIfNeeded(address.GetType() == NA_BROADCAST);

    auto query = std::make_unique<SourceQueryRules>(sockets_.back().socket);
    auto response = query->SendRulesQuery(address);
    queries_[address].emplace_back(std::move(query), high_resolution_clock::now());

    SQResponseInfo<SQ_RULES> result = co_await response;

    if (caller_ctx)
    {
        co_await caller_ctx->SwitchTo();
    }

    co_return result;
}

result<SQResponseInfo<SQ_PLAYERS>> MultiSourceQuery::GetPlayersAsync(netadr_t address)
{
    std::shared_ptr<SynchronizationContext> caller_ctx = SynchronizationContext::Current();

    co_await sync_ctx_->SwitchTo();

    CreateSocketIfNeeded(address.GetType() == NA_BROADCAST);

    auto query = std::make_unique<SourceQueryPlayers>(sockets_.back().socket);
    auto response = query->SendPlayersQuery(address);
    queries_[address].emplace_back(std::move(query), high_resolution_clock::now());

    SQResponseInfo<SQ_PLAYERS> result = co_await response;

    if (caller_ctx)
    {
        co_await caller_ctx->SwitchTo();
    }

    co_return result;
}

result<void> MultiSourceQuery::SwitchToNewSocket(bool broadcast)
{
    std::shared_ptr<SynchronizationContext> caller_ctx = SynchronizationContext::Current();
    co_await sync_ctx_->SwitchTo();

    CreateSocket(broadcast);

    if (caller_ctx)
    {
        co_await caller_ctx->SwitchTo();
    }
}

void MultiSourceQuery::MainLoop()
{
    try
    {
        while (!cancellation_token_->IsCanceled())
        {
            NCL_PROFILE_NAMED_SCOPE("MainLoop")

            auto current_time = high_resolution_clock::now();

            ReceiveAndAssembleBuffers();
            ProcessTimeoutQueries(current_time);
            ProcessIncomingBuffers(current_time);
            CloseExpiredSockets(current_time);

            {
                NCL_PROFILE_NAMED_SCOPE("Update")
                manual_sync_ctx_->Update();
            }

            // TODO make conditional variable
            std::this_thread::sleep_for(5ms);
        }
    }
    catch (const TaskCoroShutdownException& e)
    {
        LogQuery("MainLoop shutdown: {}", e.what());
    }

    main_loop_done_ = true;
}

void MultiSourceQuery::AssembleBuffer(ByteBuffer& buffer, netadr_t from_addr)
{
    NCL_PROFILE_SCOPE()

    auto current_time = high_resolution_clock::now();

    int32_t packet_type{};
    buffer >> packet_type;

    if (packet_type == SQ_HEADER_SIMPLE)
    {
        buffer.Seek(0);
        recv_[from_addr].emplace_back(buffer, current_time);
    }
    else if (packet_type == SQ_HEADER_MULTI)
    {
        int32_t requestid{};
        uint8_t numpacket{}, numpackets{};

        buffer >> requestid >> numpacket;
        numpackets = numpacket & 0xF;
        numpacket >>= 0x4;

        auto it = std::find_if(
            recv_[from_addr].begin(),
            recv_[from_addr].end(),
            [requestid](const RecvData& item) { return item.requestid == requestid; }
        );
        bool create_new = it == recv_[from_addr].end();

        RecvData& multi_info = create_new ? recv_[from_addr].emplace_back(current_time) : *it;

        if (create_new)
        {
            multi_info.requestid = requestid;
            multi_info.numpackets = numpackets;
        }

        if (multi_info.recv_done)
        {
            LogQuery("Received another packet for a completed request");
            return;
        }

        if (multi_info.numpackets != numpackets)
        {
            multi_info.has_error = true;
            multi_info.recv_done = true;
            LogQuery("Inconsistent packet count (first: {}, current: {})", multi_info.numpackets, numpackets);
            return;
        }

        auto avail = (size_t)(buffer.Size() - buffer.Tell());
        multi_info.packets[numpacket].Resize(avail);
        buffer.Read(multi_info.packets[numpacket].GetBuffer(), avail);
        multi_info.received++;

        if (multi_info.received >= numpackets)
        {
            multi_info.recv_buffer.Clear();

            for (uint8_t i = 0; i < numpackets; ++i)
                multi_info.recv_buffer.Write(multi_info.packets[i].GetBuffer(), (size_t)multi_info.packets[i].Size());

            multi_info.recv_buffer.Seek(0);
            multi_info.has_error = false;
            multi_info.recv_done = true;
        }
    }
}

void MultiSourceQuery::ProcessIncomingBuffers(high_resolution_clock::time_point current_time)
{
    NCL_PROFILE_SCOPE()

    for (auto& rcv : recv_)
    {
        netadr_t address = rcv.first;
        std::vector<RecvData>& buffers = rcv.second;

        for (auto it = buffers.begin(); it != buffers.end(); )
        {
            if (it->has_error)
            {
                LogQuery("Dropping a buffer with error. addr: {}", address.ToString());
                it = buffers.erase(it);
                continue;
            }

            if (GetElapsedMs(current_time, it->first_packet_time) >= kMaxBufferHoldsTimeMs)
            {
                LogQuery("Dropping a buffer by timeout. addr: {}", address.ToString());
                it = buffers.erase(it);
                continue;
            }

            if (it->recv_done)
            {
                ProcessQueries(address, it->recv_buffer);
                it = buffers.erase(it);
                continue;
            }

            it++;
        }
    }
}

void MultiSourceQuery::ProcessQueries(netadr_t address, ByteBuffer& buffer)
{
    NCL_PROFILE_SCOPE()

    netadr_t query_address = address;
    if (!queries_.contains(query_address))
    {
        query_address.SetIP(INADDR_BROADCAST);
        query_address.SetType(NA_BROADCAST);

        if (!queries_.contains(query_address))
            return;
    }

    auto& addr_queries = queries_[query_address];
    auto current_time = high_resolution_clock::now();

    int32_t code{};
    char type{};
    buffer >> code >> type;

    if (type == S2C_CHALLENGE)
    {
        int32_t challenge{};
        buffer >> challenge;

        for (auto& data : addr_queries)
        {
            data.query->ChallengeReceived(address, challenge, GetElapsedMs(current_time, data.send_time));
            break; // TODO Remember the reason for break. Most likely, the loop is not needed.
        }
    }
    else
    {
        for (auto it = addr_queries.begin(); it != addr_queries.end(); it++)
        {
            if (it->query->TryResolve(address, buffer, type, GetElapsedMs(current_time, it->send_time)))
            {
                addr_queries.erase(it);
                break;
            }
        }
    }

    if (queries_[query_address].empty())
        queries_.erase(query_address);
}

void MultiSourceQuery::ProcessTimeoutQueries(high_resolution_clock::time_point current_time)
{
    NCL_PROFILE_SCOPE()

    for (auto& q : queries_)
    {
        netadr_t address = q.first;
        auto& addr_query = q.second;

        for (auto it = addr_query.begin(); it != addr_query.end(); )
        {
            uint32_t ellapsed = GetElapsedMs(current_time, it->send_time);
            if (ellapsed > timeout_ms_)
            {
                if (it->retry >= retries_)
                {
                    LogQuery("Resolving a request by timeout. ms: {}; addr: {}", ellapsed, address.ToString());
                    it->query->Resolve(SQErrorCode::Timeout, address);
                    it = addr_query.erase(it);
                    continue;
                }
                else
                {
                    it->query->Send(address);
                    //it->send_time = current_time;
                    it->retry++;
                }
            }

            it++;
        }
    }
}

void MultiSourceQuery::ReceiveAndAssembleBuffers()
{
    NCL_PROFILE_SCOPE()

    int cycle_guard = 1000;
    int total_bytes_received;
    int sockets_count = std::min((int)sockets_.size(), FD_SETSIZE);

    if (sockets_count == 0)
        return;

    do
    {
        fd_set set;
        FD_ZERO(&set);
        SOCKET max_socket = 0;
        for (int i = 0; i < sockets_count; i++)
        {
            FD_SET(sockets_[i].socket, &set);
            max_socket = std::max(max_socket, sockets_[i].socket);
        }

        timeval timeout {0, 0};

        // Windows' select() ignores its first argument; POSIX requires it to be the
        // highest fd in any of the sets, plus one.
#ifdef _WIN32
        int ready_sockets = select(0, &set, nullptr, nullptr, &timeout);
#else
        int ready_sockets = select(max_socket + 1, &set, nullptr, nullptr, &timeout);
#endif
        if (ready_sockets == 0 || ready_sockets == SOCKET_ERROR)
        {
            if (ready_sockets == SOCKET_ERROR)
            {
                LogQuery("select completed with SOCKET_ERROR: {}", WSAGetLastError());
            }

            return;
        }

        total_bytes_received = 0;

        for (int i = 0; i < sockets_count && ready_sockets > 0; i++)
        {
            SOCKET socket = sockets_[i].socket;

            if (!FD_ISSET(socket, &set))
                continue;

            sockaddr from_addr {};

            // ioctlsocket()/u_long is a Winsock-only wrapper; plain ioctl() with an int
            // out-param does the same job on POSIX (also true of recvfrom()'s from_len).
#ifdef _WIN32
            int from_len = sizeof(from_addr);
            u_long pending = 0;
            bool pending_ok = ioctlsocket(socket, FIONREAD, &pending) == 0;
#else
            socklen_t from_len = sizeof(from_addr);
            int pending = 0;
            bool pending_ok = ioctl(socket, FIONREAD, &pending) == 0;
#endif
            size_t recv_capacity = 65535;

            if (pending_ok && pending > 0)
            {
                recv_capacity = (size_t)std::min<decltype(pending)>(pending, 65535);
            }

            ByteBuffer recv_buffer(recv_capacity);
            recv_buffer.Seek(0);

            int bytes_received = recvfrom(socket, (char*)recv_buffer.GetBuffer(), (int)recv_buffer.Size(), 0, &from_addr, &from_len);
            if (bytes_received == SOCKET_ERROR)
            {
                LogQuery("recvfrom completed with error: {}", WSAGetLastError());
                break;
            }

            if (bytes_received > 0)
            {
                netadr_t netadr{};
                netadr.SetFromSockadr(&from_addr);

                recv_buffer.Resize(bytes_received);
                AssembleBuffer(recv_buffer, netadr);
            }

            total_bytes_received += bytes_received;
            ready_sockets--;
        }
    } while (total_bytes_received > 0 && cycle_guard-- > 0);
}

void MultiSourceQuery::CloseExpiredSockets(high_resolution_clock::time_point current_time)
{
    NCL_PROFILE_SCOPE()

    for (auto it = sockets_.begin(); it != sockets_.end(); )
    {
        if (current_time > it->close_time)
        {
            closesocket(it->socket);
            it = sockets_.erase(it);
            continue;
        }

        it++;
    }
}

void MultiSourceQuery::CreateSocket(bool broadcast)
{
    NCL_PROFILE_SCOPE()

    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

    if (broadcast)
    {
        int opt_broadcast = 1;
        setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char*)&opt_broadcast, sizeof(opt_broadcast));
    }

    sockets_.emplace_back(s, high_resolution_clock::now() + milliseconds(kSocketLifeTimeMs));
}

void MultiSourceQuery::CreateSocketIfNeeded(bool broadcast)
{
    NCL_PROFILE_SCOPE()

    if (!sockets_.empty())
    {
        int opt_broadcast;
#ifdef _WIN32
        int opt_broadcast_len = sizeof(opt_broadcast);
#else
        socklen_t opt_broadcast_len = sizeof(opt_broadcast);
#endif

        SOCKET s = sockets_.back().socket;
        if (getsockopt(s, SOL_SOCKET, SO_BROADCAST, (char*)&opt_broadcast, &opt_broadcast_len) != SOCKET_ERROR)
        {
            if ((bool)opt_broadcast == broadcast)
                return;
        }
    }

    CreateSocket(broadcast);
}
