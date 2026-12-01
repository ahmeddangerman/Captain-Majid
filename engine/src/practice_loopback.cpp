#include "practice_loopback.hpp"
#include "captain/practice_timing.hpp"
#include <algorithm>
#include <charconv>
#include <limits>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace captain {
namespace {
constexpr auto request_timeout=std::chrono::seconds(5);

class ConnectionError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};
}

std::uint32_t parse_practice_host(std::string_view text) {
    const auto invalid="Use a private IPv4 address for --match-host";
    std::uint32_t result=0;
    for(unsigned index=0;index<4;++index) {
        const auto separator=text.find('.');
        if((separator==std::string_view::npos)!=(index==3))throw std::invalid_argument(invalid);
        const auto part=text.substr(0,separator);
        if(part.empty() || (part.size()>1 && part.front()=='0'))throw std::invalid_argument(invalid);
        unsigned number=0;
        const auto last=part.data()+part.size();
        const auto parsed=std::from_chars(part.data(),last,number);
        if(parsed.ec!=std::errc{} || parsed.ptr!=last || number>255)throw std::invalid_argument(invalid);
        result=(result<<8)|number;
        if(index<3)text.remove_prefix(separator+1);
    }
    const auto first=result>>24, second=(result>>16)&255u;
    if(first==10 || first==127 || (first==172 && second>=16 && second<=31) || (first==192 && second==168))
        return result;
    throw std::invalid_argument(invalid);
}

struct PracticeLoopback::Socket {
#ifdef _WIN32
    struct Winsock {
        Winsock() {
            WSADATA data{};
            if(WSAStartup(MAKEWORD(2,2),&data)!=0)throw ConnectionError("Cannot initialize practice networking");
        }
        ~Winsock() { WSACleanup(); }
    } winsock;
    SOCKET handle=INVALID_SOCKET;
    static constexpr auto invalid=INVALID_SOCKET;
    using AddressLength=int;
    static bool connect_pending() { return WSAGetLastError()==WSAEWOULDBLOCK; }
    static bool retry_io() { const auto code=WSAGetLastError();return code==WSAEWOULDBLOCK || code==WSAEINTR; }
    ~Socket() { if(handle!=invalid)closesocket(handle); }
#else
    int handle=-1;
    static constexpr auto invalid=-1;
    using AddressLength=socklen_t;
    static bool connect_pending() { return errno==EINPROGRESS || errno==EINTR; }
    static bool retry_io() { return errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR; }
    ~Socket() { if(handle!=invalid)::close(handle); }
#endif
    bool connecting=true;

    void open(const PracticeLoopbackOptions& options) {
        handle=::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
        if(handle==invalid)throw ConnectionError("Cannot open the shared match connection");
#ifdef _WIN32
        u_long nonblocking=1;
        if(ioctlsocket(handle,FIONBIO,&nonblocking)!=0)
#else
        const auto flags=fcntl(handle,F_GETFL);
        if(flags<0 || fcntl(handle,F_SETFL,flags|O_NONBLOCK)<0)
#endif
            throw ConnectionError("Cannot configure the shared match connection");
#if defined(SO_NOSIGPIPE) && !defined(MSG_NOSIGNAL)
        const int one=1;
        if(setsockopt(handle,SOL_SOCKET,SO_NOSIGPIPE,&one,sizeof(one))!=0)
            throw ConnectionError("Cannot configure shared match socket writes");
#endif
        sockaddr_in address{};
        address.sin_family=AF_INET;
        address.sin_addr.s_addr=htonl(options.address);
        address.sin_port=htons(options.port);
        const auto result=::connect(handle,reinterpret_cast<const sockaddr*>(&address),sizeof(address));
        if(result!=0 && !connect_pending())throw ConnectionError("Cannot connect to the shared match host");
    }

    bool connected() {
        if(!connecting)return true;
#ifdef _WIN32
        fd_set writable{},failed{};
        FD_SET(handle,&writable);
        FD_SET(handle,&failed);
        const timeval no_wait{};
        const auto status=::select(0,nullptr,&writable,&failed,&no_wait);
#else
        pollfd descriptor{handle,POLLOUT,0};
        const auto status=::poll(&descriptor,1,0);
#endif
        if(status<0 && !retry_io())throw ConnectionError("Cannot check the shared match connection");
        if(status<=0)return false;
        int error=0;
        AddressLength size=sizeof(error);
        if(getsockopt(handle,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&error),&size)!=0 || error)
            throw ConnectionError("Cannot connect to the shared match host");
        const int one=1;
        if(setsockopt(handle,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&one),sizeof(one))!=0)
            throw ConnectionError("Cannot configure shared match socket writes");
        connecting=false;
        return true;
    }

    void write(std::string& pending) const {
        if(pending.empty())return;
#ifdef MSG_NOSIGNAL
        constexpr int flags=MSG_NOSIGNAL;
#else
        constexpr int flags=0;
#endif
        const auto sent=::send(handle,pending.data(),static_cast<int>(pending.size()),flags);
        if(sent<0 && retry_io())return;
        if(sent<=0)throw ConnectionError("The shared match disconnected");
        pending.erase(0,static_cast<std::size_t>(sent));
    }

    std::optional<std::string> reply(std::string& pending,bool buffered) const {
        constexpr std::size_t maximum_line=1024;
        auto newline=pending.find('\n');
        if(newline==std::string::npos) {
            char bytes[maximum_line];
            const auto received=::recv(handle,bytes,sizeof(bytes),0);
            if(received<0 && retry_io())return {};
            if(received<=0)throw ConnectionError("The shared match disconnected");
            pending.append(bytes,static_cast<std::size_t>(received));
            newline=pending.find('\n');
        }
        if((newline==std::string::npos && pending.size()>=maximum_line) ||
           (newline!=std::string::npos && (newline>=maximum_line || (!buffered && newline+1!=pending.size()))))
            throw std::runtime_error("Invalid message framing from the shared match host");
        if(newline==std::string::npos)return {};
        auto message=pending.substr(0,newline);
        pending.erase(0,newline+1);
        return message;
    }
};

PracticeLoopback::PracticeLoopback(const PracticeRun& run,PracticeLoopbackOptions options,std::uint64_t tick)
    :options_(options),peer_(run,options.seat,tick) {}

PracticeLoopback::~PracticeLoopback()=default;

bool PracticeLoopback::ready() const {
    const auto limit=confirmed_buffered_input_ ? buffered_limit_ : minimum_buffered_ticks;
    return socket_ && peer_.ready() && (!options_.buffered || buffered_inputs_.size()<limit);
}

void PracticeLoopback::open_socket() {
    auto socket=std::make_unique<Socket>();
    socket->open(options_);
    socket_=std::move(socket);
}

bool PracticeLoopback::reconnect() {
    if(first_connection_ || socket_)return true;
    try {
        open_socket();
        send_join(true);
        reconnect_deadline_=Clock::now()+std::chrono::milliseconds(750);
        connection_error_.clear();
        return true;
    } catch(const ConnectionError& error) {
        connection_error_=error.what();
        return false;
    }
}

void PracticeLoopback::send_join(bool reconnecting) {
    auto command=reconnecting ? peer_.rejoin_command() : peer_.join_command();
    if(options_.buffered) {
        command+=" stream1";
        buffered_limit_=minimum_buffered_ticks;
        confirmed_buffered_input_=false;
    }
    send_request(std::move(command));
}

void PracticeLoopback::send_request(std::string request) {
    if(request_started_ || !outgoing_.empty())throw std::runtime_error("A shared match request is already queued");
    if(request.compare(0,6,"input ")==0) {
        submitted_at_=Clock::now();
        if(combined_inputs_) {
            legacy_submission_=request;
            request.replace(0,5,"input-confirm");
        }
    }
    request.push_back('\n');
    outgoing_=std::move(request);
    request_started_=Clock::now();
}

bool PracticeLoopback::submit(ClientButtonSample sample) {
    if(options_.buffered) {
        if(!ready())return false;
        buffered_inputs_.push_back({sample,Clock::now()});
        return true;
    }
    send_request(peer_.submit(sample));
    try {
        socket_->write(outgoing_);
        return true;
    } catch(const ConnectionError& error) {
        disconnect(error.what());
        return false;
    }
}

void PracticeLoopback::send_buffered_inputs(Clock::time_point now) {
    if(peer_.tick()>std::numeric_limits<std::uint64_t>::max()-buffered_inputs_.size())
        throw std::runtime_error("The shared match reached its tick limit");
    for(;sent_inputs_<buffered_inputs_.size();++sent_inputs_) {
        const auto& sample=buffered_inputs_[sent_inputs_].buttons;
        outgoing_+="sample "+std::to_string(peer_.tick()+sent_inputs_+1)+' '+
                   std::to_string(sample.held)+' '+std::to_string(sample.pressed)+'\n';
    }
    if(!request_started_ && now>=next_poll_) {
        outgoing_+="ping\n";
        next_poll_=now+std::chrono::seconds(1);
        request_started_=now;
    }
}

void PracticeLoopback::measure_buffered_delay(Clock::time_point sent,Clock::time_point received) {
    // Leave room for a confirmation to make the round trip while sampling continues.
    constexpr auto interval=PracticeTickSchedule::interval;
    const auto elapsed=std::chrono::ceil<std::chrono::milliseconds>(received-sent);
    const auto intervals=(elapsed+interval-std::chrono::milliseconds(1))/interval;
    buffered_limit_=static_cast<std::size_t>(
        std::clamp<std::int64_t>(intervals+1,minimum_buffered_ticks,practice_buffered_ticks));
}

void PracticeLoopback::accept_buffered_reply(PracticeRun& run,PracticeCapture* capture,std::string_view reply,
                                             Clock::time_point now) {
    if(peer_.ready()) {
        if(reply=="pong" && request_started_) {
            measure_buffered_delay(*request_started_,now);
            request_started_.reset();
            return;
        }
        if(reply.substr(0,15)=="error sequence " || reply=="error buffer-full")
            throw ConnectionError("The shared match position changed. Reconnect to continue.");
        if(!sent_inputs_)throw std::runtime_error("Unexpected buffered match input");
        peer_.commit_buffered_input(run,reply,buffered_inputs_.front().buttons,capture);
        buffered_inputs_.pop_front();
        --sent_inputs_;
        confirmed_buffered_input_=true;
        return;
    }
    const auto started=request_started_;
    request_started_.reset();
    const auto before=peer_.tick();
    std::vector<ClientButtonSample> sent;
    if(reply.substr(0,3)=="ok " && sent_inputs_) {
        sent.reserve(sent_inputs_);
        for(std::size_t i=0;i<sent_inputs_;++i)sent.push_back(buffered_inputs_[i].buttons);
    }
    auto next=peer_.accept(run,reply,capture,std::move(sent));
    if(sent_inputs_ && (peer_.tick()!=before || peer_.ready())) {
        // Rejoin keeps any local inputs that were sampled but not confirmed.
        buffered_inputs_.erase(buffered_inputs_.begin(),buffered_inputs_.begin()+(peer_.tick()-before));
        sent_inputs_=0;
    }
    if(next)send_request(std::move(*next));
    if(peer_.ready()) {
        if(started)measure_buffered_delay(*started,now);
        next_poll_=now+std::chrono::seconds(1);
    }
}

void PracticeLoopback::disconnect(const char* error) {
    socket_.reset();
    outgoing_.clear();
    incoming_.clear();
    legacy_submission_.clear();
    reconnect_deadline_.reset();
    request_started_.reset();
    submitted_at_.reset();
    waiting_=false;
    connection_error_=error;
}

bool PracticeLoopback::update(PracticeRun& run,PracticeCapture* capture,Clock::time_point now) {
    try {
        // The window already handles connection failures from update().
        // Start here so an immediate socket error can use that same retry flow.
        if(first_connection_) {
            first_connection_=false;
            open_socket();
            send_join(false);
        }
        return socket_ && update_connected(run,capture,now);
    } catch(const ConnectionError& error) {
        disconnect(error.what());
        return true;
    }
}

bool PracticeLoopback::update_connected(PracticeRun& run,PracticeCapture* capture,Clock::time_point now) {
    if(request_started_ && now-*request_started_>=request_timeout)
        throw ConnectionError("The shared match host did not respond");
    if(!socket_->connected())return false;
    socket_->write(outgoing_);
    if(!options_.buffered && !outgoing_.empty())return false;
    const auto previous=peer_.tick();
    const auto limit=options_.buffered ? practice_buffered_ticks+1 : 1;
    for(std::size_t index=0;index<limit;++index) {
        auto reply=socket_->reply(incoming_,options_.buffered);
        if(!reply)break;
        if(*reply=="error role-in-use") {
            if(!reconnect_deadline_ || now>=*reconnect_deadline_)
                throw ConnectionError("The player's previous connection is still closing");
            socket_.reset();
            incoming_.clear();
            request_started_.reset();
            open_socket();
            send_join(true);
            return false;
        }
        reconnect_deadline_.reset();
        if(*reply=="error host-failed" || *reply=="error recording")
            throw ConnectionError("The shared match host stopped");
        if(*reply=="error mode")
            throw std::runtime_error("The host and both players must choose the same buffered match option");
        if(options_.buffered)accept_buffered_reply(run,capture,*reply,now);
        else {
            request_started_.reset();
            auto legacy=std::move(legacy_submission_);
            legacy_submission_.clear();
            if(*reply=="error malformed" && !legacy.empty()) {
                // Older development hosts understand the separate state and history replies.
                combined_inputs_=false;
                send_request(std::move(legacy));
            } else if(auto next=peer_.accept(run,*reply,capture))send_request(std::move(*next));
            next_poll_=now+(peer_.waiting_for_input() ? std::chrono::milliseconds(10) : std::chrono::seconds(1));
        }
    }
    const bool advanced=peer_.tick()!=previous;
    if(options_.buffered) {
        if(peer_.ready())send_buffered_inputs(now);
        if(buffered_inputs_.empty())submitted_at_.reset();
        else submitted_at_=buffered_inputs_.front().sampled_at;
    } else {
        if(advanced)submitted_at_.reset();
        if(!request_started_ && (peer_.waiting_for_input() || peer_.ready()) && now>=next_poll_)
            send_request(peer_.poll_state());
    }
    socket_->write(outgoing_);
    const bool was_waiting=waiting_;
    waiting_=submitted_at_ && now-*submitted_at_>=std::chrono::milliseconds(500);
    return advanced || waiting_!=was_waiting;
}

}
