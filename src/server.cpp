#include "server.hpp"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
#include <iostream>
#include <sstream>

namespace dkv {

ThreadPool::ThreadPool(size_t num_threads) : stop_(false) {
    for (size_t i = 0; i < num_threads; ++i) {
        workers_.emplace_back(&ThreadPool::workerThread, this);
    }
}

ThreadPool::~ThreadPool() {
    shutdown();
}

void ThreadPool::enqueue(std::function<void()> task) {
    {
        std::unique_lock<std::mutex> lock(queue_mutex_);
        tasks_.push(std::move(task));
    }
    condition_.notify_one();
}

void ThreadPool::shutdown() {
    {
        std::unique_lock<std::mutex> lock(queue_mutex_);
        stop_ = true;
    }
    condition_.notify_all();
    
    for (auto& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

void ThreadPool::workerThread() {
    while (true) {
        std::function<void()> task;
        {
            std::unique_lock<std::mutex> lock(queue_mutex_);
            condition_.wait(lock, [this] { return stop_ || !tasks_.empty(); });
            
            if (stop_ && tasks_.empty()) {
                return;
            }
            
            if (!tasks_.empty()) {
                task = std::move(tasks_.front());
                tasks_.pop();
            }
        }
        
        if (task) {
            task();
        }
    }
}

Server::Server(const std::string& node_id, 
               const std::string& address, 
               uint16_t port,
               size_t num_threads,
               size_t replication_factor)
    : node_id_(node_id)
    , address_(address)
    , port_(port)
    , replication_factor_(replication_factor)
    , server_fd_(-1)
    , running_(false)
    , thread_pool_(num_threads)
    , total_requests_(0)
    , successful_requests_(0)
    , version_counter_(0) {
    
    auto self_node = std::make_shared<Node>(node_id_, address_, port_);
    hash_ring_.addNode(self_node);
}

Server::~Server() {
    stop();
}

void Server::start() {
    server_fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd_ < 0) {
        throw std::runtime_error("Failed to create socket");
    }
    
    int opt = 1;
    setsockopt(server_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    
    struct sockaddr_in address;
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port_);
    
    if (bind(server_fd_, (struct sockaddr*)&address, sizeof(address)) < 0) {
        close(server_fd_);
        throw std::runtime_error("Failed to bind to port " + std::to_string(port_));
    }
    
    if (listen(server_fd_, 128) < 0) {
        close(server_fd_);
        throw std::runtime_error("Failed to listen on socket");
    }
    
    running_ = true;
    accept_thread_ = std::thread(&Server::acceptLoop, this);
    
    std::cout << "Server " << node_id_ << " started on port " << port_ << std::endl;
}

void Server::stop() {
    running_ = false;
    
    if (server_fd_ >= 0) {
        shutdown(server_fd_, SHUT_RDWR);
        close(server_fd_);
        server_fd_ = -1;
    }
    
    if (accept_thread_.joinable()) {
        accept_thread_.join();
    }
    
    thread_pool_.shutdown();
}

void Server::addPeer(const std::string& node_id, const std::string& address, uint16_t port) {
    auto node = std::make_shared<Node>(node_id, address, port);
    hash_ring_.addNode(node);
}

void Server::removePeer(const std::string& node_id) {
    hash_ring_.removeNode(node_id);
}

void Server::acceptLoop() {
    while (running_) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        
        int client_fd = accept(server_fd_, (struct sockaddr*)&client_addr, &client_len);
        if (client_fd < 0) {
            if (running_) {
                std::cerr << "Accept failed" << std::endl;
            }
            continue;
        }
        
        thread_pool_.enqueue([this, client_fd]() {
            handleClient(client_fd);
        });
    }
}

void Server::handleClient(int client_fd) {
    char buffer[4096];
    ssize_t bytes_read = recv(client_fd, buffer, sizeof(buffer) - 1, 0);
    
    total_requests_++;
    
    if (bytes_read <= 0) {
        close(client_fd);
        return;
    }
    
    buffer[bytes_read] = '\0';
    std::string request_data(buffer, bytes_read);
    
    try {
        Request req = parseRequest(request_data);
        Response resp;
        
        switch (req.op) {
            case OpCode::PUT: {
                uint64_t version = version_counter_++;
                bool success = storage_.put(req.key, req.value, version);
                
                if (success && hash_ring_.getNodeCount() > 1) {
                    replicateToNodes(req.key, req.value, version);
                }
                
                resp.success = success;
                resp.version = version;
                successful_requests_++;
                break;
            }
            
            case OpCode::GET: {
                auto value = storage_.get(req.key);
                if (value) {
                    resp.success = true;
                    resp.value = value->data;
                    resp.version = value->version;
                    successful_requests_++;
                } else {
                    resp.success = false;
                    resp.error = "Key not found";
                }
                break;
            }
            
            case OpCode::DELETE: {
                bool success = storage_.remove(req.key);
                resp.success = success;
                if (success) successful_requests_++;
                break;
            }
            
            case OpCode::REPLICATE: {
                bool success = storage_.put(req.key, req.value, req.version);
                resp.success = success;
                break;
            }
            
            case OpCode::PING: {
                resp.success = true;
                successful_requests_++;
                break;
            }
        }
        
        std::string response_data = serializeResponse(resp);
        send(client_fd, response_data.c_str(), response_data.size(), 0);
        
    } catch (const std::exception& e) {
        Response resp;
        resp.success = false;
        resp.error = e.what();
        std::string response_data = serializeResponse(resp);
        send(client_fd, response_data.c_str(), response_data.size(), 0);
    }
    
    close(client_fd);
}

Request Server::parseRequest(const std::string& data) {
    std::istringstream iss(data);
    Request req;
    
    std::string op_str;
    std::getline(iss, op_str);
    
    if (op_str == "PUT") req.op = OpCode::PUT;
    else if (op_str == "GET") req.op = OpCode::GET;
    else if (op_str == "DELETE") req.op = OpCode::DELETE;
    else if (op_str == "REPLICATE") req.op = OpCode::REPLICATE;
    else if (op_str == "PING") req.op = OpCode::PING;
    else throw std::runtime_error("Invalid operation");
    
    std::getline(iss, req.key);
    
    if (req.op == OpCode::PUT || req.op == OpCode::REPLICATE) {
        std::string version_str;
        std::getline(iss, version_str);
        req.version = std::stoull(version_str);
        std::getline(iss, req.value);
    }
    
    return req;
}

std::string Server::serializeResponse(const Response& resp) {
    std::ostringstream oss;
    oss << (resp.success ? "OK" : "ERROR") << "\n";
    
    if (resp.success) {
        oss << resp.value << "\n";
        oss << resp.version << "\n";
    } else {
        oss << resp.error << "\n";
    }
    
    return oss.str();
}

void Server::replicateToNodes(const std::string& key, const std::string& value, uint64_t version) {
    auto replicas = hash_ring_.getReplicaNodes(key, replication_factor_);
    
    Request req;
    req.op = OpCode::REPLICATE;
    req.key = key;
    req.value = value;
    req.version = version;
    
    for (const auto& node : replicas) {
        if (node->id == node_id_) {
            continue;
        }
        
        thread_pool_.enqueue([this, node, req]() {
            sendToNode(node, req);
        });
    }
}

bool Server::sendToNode(std::shared_ptr<Node> node, const Request& req) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        return false;
    }
    
    struct sockaddr_in serv_addr;
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(node->port);
    
    if (inet_pton(AF_INET, node->address.c_str(), &serv_addr.sin_addr) <= 0) {
        close(sock);
        return false;
    }
    
    struct timeval timeout;
    timeout.tv_sec = 1;
    timeout.tv_usec = 0;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    
    if (connect(sock, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        close(sock);
        return false;
    }
    
    std::ostringstream oss;
    switch (req.op) {
        case OpCode::REPLICATE: oss << "REPLICATE\n"; break;
        case OpCode::PING: oss << "PING\n"; break;
        default: oss << "UNKNOWN\n";
    }
    
    oss << req.key << "\n";
    if (req.op == OpCode::REPLICATE) {
        oss << req.version << "\n";
        oss << req.value << "\n";
    }
    
    std::string request_data = oss.str();
    send(sock, request_data.c_str(), request_data.size(), 0);
    
    char buffer[4096];
    ssize_t bytes_read = recv(sock, buffer, sizeof(buffer) - 1, 0);
    
    close(sock);
    
    return bytes_read > 0;
}

bool Server::put(const std::string& key, const std::string& value) {
    uint64_t version = version_counter_++;
    bool success = storage_.put(key, value, version);
    
    if (success && hash_ring_.getNodeCount() > 1) {
        replicateToNodes(key, value, version);
    }
    
    return success;
}

std::optional<std::string> Server::get(const std::string& key) {
    auto value = storage_.get(key);
    if (value) {
        return value->data;
    }
    return std::nullopt;
}

bool Server::remove(const std::string& key) {
    return storage_.remove(key);
}

}
