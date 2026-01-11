#include "server.hpp"
#include <iostream>
#include <vector>
#include <memory>
#include <thread>
#include <csignal>
#include <atomic>

using namespace dkv;

std::atomic<bool> running(true);

void signalHandler(int) {
    running = false;
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cout << "Usage: " << argv[0] << " <num_nodes> <base_port>" << std::endl;
        return 1;
    }
    
    signal(SIGINT, signalHandler);
    
    int num_nodes = std::stoi(argv[1]);
    uint16_t base_port = std::stoi(argv[2]);
    
    std::vector<std::unique_ptr<Server>> servers;
    std::vector<std::thread> threads;
    
    for (int i = 0; i < num_nodes; ++i) {
        auto server = std::make_unique<Server>(
            "node_" + std::to_string(i), "127.0.0.1", base_port + i, 8, 3);
        
        threads.emplace_back([&server]() {
            server->start();
            while (running) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        });
        
        servers.push_back(std::move(server));
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    
    for (int i = 0; i < num_nodes; ++i) {
        for (int j = 0; j < num_nodes; ++j) {
            if (i != j) {
                servers[i]->addPeer("node_" + std::to_string(j), "127.0.0.1", base_port + j);
            }
        }
    }
    
    std::cout << "Cluster ready on ports " << base_port << "-" << (base_port + num_nodes - 1) << std::endl;
    std::cout << "Press Ctrl+C to stop" << std::endl;
    
    while (running) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    
    for (auto& server : servers) {
        server->stop();
    }
    
    for (auto& thread : threads) {
        if (thread.joinable()) {
            thread.join();
        }
    }
    
    return 0;
}
