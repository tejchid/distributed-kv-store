#include "server.hpp"
#include <iostream>
#include <csignal>
#include <atomic>

using namespace dkv;

std::atomic<bool> running(true);

void signalHandler(int signum) {
    std::cout << "\nShutting down server..." << std::endl;
    running = false;
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cout << "Usage: " << argv[0] << " <port>" << std::endl;
        return 1;
    }
    
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    uint16_t port = std::stoi(argv[1]);
    
    try {
        Server server("node_0", "127.0.0.1", port, 8, 1);
        server.start();
        
        std::cout << "Server running. Press Ctrl+C to stop" << std::endl;
        
        while (running) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
        
        server.stop();
        
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
    
    return 0;
}
