#include <boost/asio/io_context.hpp>
#include <boost/asio/strand.hpp>
#include <iostream>
#include <vector>
#include <optional>
#include <memory>

using std::cout;
using std::vector;
using std::optional;
using std::nullopt;
using boost::asio::io_context;
using strand_t = boost::asio::strand<io_context::executor_type>;
using std::shared_ptr;
using std::unique_ptr;
using std::string;

// todo: detail namespace
template<typename T>
struct Channel {
  Channel(io_context& io)
  : m_msgs(),
    m_strand(std::move(boost::asio::make_strand(io))),
    m_handler(nullopt),
    m_rx_dropped(false),
    m_tx_dropped(false)
  {}

  using HandlerType = std::function<void(vector<T>& msgs)>;

  vector<T> m_msgs;
  strand_t m_strand;
  optional<HandlerType> m_handler;
  bool m_rx_dropped;
  bool m_tx_dropped;
};

template<typename T>
struct Tx {
  Tx(shared_ptr<Channel<T>> channel) : m_channel(std::move(channel)) {}
  Tx(const Tx& tx) = delete;
  Tx(Tx&& tx) = delete;
  Tx& operator=(const Tx& tx) = delete;
  Tx& operator=(Tx&& tx) = delete;

  bool send(T&& msg) {
    if (m_channel->m_rx_dropped) return false;
    boost::asio::post(m_channel->m_strand, [msg_=std::move(msg), channel=m_channel]()mutable{
      if (channel->m_rx_dropped) return;
      channel->m_msgs.push_back(std::move(msg_));
      if (channel->m_handler) {
        auto &handler = *channel->m_handler;
        handler(channel->m_msgs);
        channel->m_msgs.clear();
        channel->m_handler = nullopt;
      }
    });;
    return true;
  }

  ~Tx() {
    auto &strand = m_channel->m_strand;
    boost::asio::post(strand, [channel=std::move(m_channel)]()mutable {
      channel->m_tx_dropped = true;
      if (not channel->m_handler) return;
      auto& handler = *channel->m_handler;
      handler(channel->m_msgs);
      channel->m_handler = nullopt;
    });
  }

private:
  std::shared_ptr<Channel<T>> m_channel;
};

template<typename T>
struct Rx {
  Rx(shared_ptr<Channel<T>> channel) : m_channel(std::move(channel)) {}
  Rx(const Rx& rx) = delete;
  Rx(Rx&& rx) = delete;
  Rx& operator=(const Rx& rx) = delete;
  Rx& operator=(Rx&& rx) = delete;

public:
  // calls handler with all pending msgs when they are available. If no more tx
  // handles, then msgs is empty. rx must remain in scope until handler is
  // called. It's recommended to stash it in the handler lambda if this isn't
  // something you can guarantee.
  void recv_many(typename Channel<T>::HandlerType handler)
  {
    boost::asio::post(m_channel->m_strand, [channel=m_channel, handler_=std::move(handler)]()mutable
    {
      if (not channel->m_msgs.empty() or channel->m_tx_dropped)
      {
        handler_(channel->m_msgs);
        channel->m_msgs.clear();
      }
      else
      {
        channel->m_handler = std::move(handler_);
      }
    });
  }

  ~Rx() {
    auto& strand = m_channel->m_strand;
    boost::asio::post(strand, [channel=std::move(m_channel)]()mutable
    {
      channel->m_rx_dropped = true;
    });
  }

private:
  shared_ptr<Channel<T>> m_channel;
};

template<typename T>
auto make_channel(io_context& io) {
  auto channel = std::make_shared<Channel<T>>(io);
  auto tx = std::make_shared<Tx<T>>(channel);
  auto rx = std::make_shared<Rx<T>>(std::move(channel));
  return std::make_pair(std::move(tx), std::move(rx));
}

template<typename ActorType, typename MsgType>
void handle_msgs(shared_ptr<ActorType> actor, shared_ptr<Rx<MsgType>> rx) {
  auto& rx_ref = *rx;
  rx_ref.recv_many([actor_=std::move(actor), rx_=std::move(rx)](auto&& msgs)mutable
  {
    if (msgs.empty()) return;
    for (auto& msg : msgs)
    {
      const auto done = actor_->handle(msg);
      if (done) return;
    }
    handle_msgs(std::move(actor_), std::move(rx_));
  });
}

template<typename ActorType>
void start_actor(shared_ptr<Rx<typename ActorType::MsgType>> rx) {
  handle_msgs(std::make_shared<ActorType>(), std::move(rx));
}

struct Timer {
};

template<typename T>
struct Msg
{
  string source;
  double time;
  T msg;
};

struct AMsg {
  string text;
};

struct MyA {
  using MsgType = Msg<AMsg>;

  bool handle(MsgType& msg) {
    cout << "Got: " << msg.msg.text << '\n';
    return false;
  }
};


int main() {
  cout << "Creating io\n";
  io_context io;

  cout << "Creating channels\n";
  auto [tx, rx] = make_channel<MyA::MsgType>(io);

  cout << "Sending msgs\n";
  tx->send(Msg<AMsg>{"bus", 0.0, {std::string("Hey")}});
  tx = nullptr;

  cout << "Starting actor\n";
  start_actor<MyA>(std::move(rx));

  cout << "Starting\n";
  io.run();
  cout << "Done\n";
  return 0;
}
