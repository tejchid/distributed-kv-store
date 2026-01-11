#ifndef SERVER_HPP
#define SERVER_HPP

#include "storage.hpp"
#include "consistent_hash.hpp"
#include <string>
#include <thread>
#include <vector>
#include <atomic>
#include <queue>
#include <condition_variable>
#include <functional>
#include <memory>
#include <cstdint>

namespace dkv {

enum class OpCode : uint8_t {
    PUT = 1,
    GET = 2,
    DELETE = 3,
    REPLICATE = 4,
    PING = 5
};

struct Request {
    OpCode op;
    std::string key;
    std::string value;
    uint64_t version;
};

struct Response {
    bool success;
    std::string value;
    uint64_t version;
    std::string error;
};

class ThreadPool {
public:
    explicit ThreadPool(size_t num_threads);
    ~ThreadPool();
    
    void enqueue(std::function<void()> task);
    void shutdown();
    
private:
    void workerThread();
    
    std::vector<std::thread> workers_;
    std::queue<std::function<void()>> tasks_;
    
    std::mutex queue_mutex_;
    std::condition_variable condition_;
    std::atomic<bool> stop_;
};

class Server {
public:
    Server(const std::string& node_id, 
           const std::string& address, 
           uint16_t port,
           size_t num_threads = 4,
           size_t replication_factor = 3);
    
    ~Server();
    
    void start();
    void stop();
    void addPeer(const std::string& node_id, const std::string& address, uint16_t port);
    void removePeer(const std::string& node_id);
    
    bool put(const std::string& key, const std::string& value);
    std::optional<std::string> get(const std::string& key);
    bool remove(const std::string& key);
    
    uint64_t getTotalRequests() const { return total_requests_.load(); }
    uint64_t getSuccessfulRequests() const { return successful_requests_.load(); }
    
    Storage& getStorage() { return storage_; }
    
private:
    void acceptLoop();
    void handleClient(int client_fd);
    
    Request parseRequest(const std::string& data);
    std::string serializeResponse(const Response& resp);
    
    void replicateToNodes(const std::string& key, const std::string& value, uint64_t version);
    bool sendToNode(std::shared_ptr<Node> node, const Request& req);
    
    std::string node_id_;
    std::string address_;
    uint16_t port_;
    size_t replication_factor_;
    
    int server_fd_;
    std::atomic<bool> running_;
    std::thread accept_thread_;
    
    ThreadPool thread_pool_;
    Storage storage_;
    ConsistentHash hash_ring_;
    
    std::atomic<uint64_t> total_requests_;
    std::atomic<uint64_t> successful_requests_;
    std::atomic<uint64_t> version_counter_;
};

}

#endif
