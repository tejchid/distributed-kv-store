#include "client.hpp"
#include <iostream>
#include <chrono>
#include <vector>
#include <algorithm>
#include <thread>
#include <random>
#include <iomanip>
#include <atomic>
#include <mutex>

using namespace dkv;
using namespace std::chrono;

struct LatencyStats {
    std::vector<double> latencies;
    std::mutex mutex;
    
    void add(double latency_ms) {
        std::lock_guard<std::mutex> lock(mutex);
        latencies.push_back(latency_ms);
    }
    
    void print() {
        std::lock_guard<std::mutex> lock(mutex);
        if (latencies.empty()) return;
        
        std::sort(latencies.begin(), latencies.end());
        
        double sum = 0;
        for (double l : latencies) sum += l;
        double avg = sum / latencies.size();
        
        size_t p50_idx = latencies.size() * 0.50;
        size_t p95_idx = latencies.size() * 0.95;
        size_t p99_idx = latencies.size() * 0.99;
        
        std::cout << std::fixed << std::setprecision(2);
        std::cout << "Latency Statistics:" << std::endl;
        std::cout << "  Min:    " << latencies.front() << " ms" << std::endl;
        std::cout << "  P50:    " << latencies[p50_idx] << " ms" << std::endl;
        std::cout << "  P95:    " << latencies[p95_idx] << " ms" << std::endl;
        std::cout << "  P99:    " << latencies[p99_idx] << " ms" << std::endl;
        std::cout << "  Max:    " << latencies.back() << " ms" << std::endl;
        std::cout << "  Avg:    " << avg << " ms" << std::endl;
    }
};

void workerThread(const std::string& server, uint16_t port, 
                  int num_ops, LatencyStats& stats, 
                  std::atomic<int>& completed, int thread_id) {
    Client client(server, port);
    client.setTimeout(2);
    
    std::random_device rd;
    std::mt19937 gen(rd() + thread_id);
    std::uniform_int_distribution<> key_dist(1, 10000);
    std::uniform_int_distribution<> op_dist(1, 100);
    
    for (int i = 0; i < num_ops; ++i) {
        std::string key = "key_" + std::to_string(key_dist(gen));
        std::string value = "value_" + std::to_string(i);
        
        auto start = high_resolution_clock::now();
        
        if (op_dist(gen) <= 70) {
            client.put(key, value);
        } else {
            client.get(key);
        }
        
        auto end = high_resolution_clock::now();
        double latency_ms = duration_cast<microseconds>(end - start).count() / 1000.0;
        
        stats.add(latency_ms);
        completed++;
    }
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cout << "Usage: " << argv[0] << " <server> <port> [threads] [ops_per_thread]" << std::endl;
        return 1;
    }
    
    std::string server = argv[1];
    uint16_t port = std::stoi(argv[2]);
    int num_threads = (argc > 3) ? std::stoi(argv[3]) : 4;
    int ops_per_thread = (argc > 4) ? std::stoi(argv[4]) : 1000;
    
    std::cout << "Benchmark: " << server << ":" << port << std::endl;
    std::cout << "Threads: " << num_threads << " | Ops: " << (num_threads * ops_per_thread) << std::endl;
    
    LatencyStats stats;
    std::atomic<int> completed(0);
    
    auto start = high_resolution_clock::now();
    
    std::vector<std::thread> threads;
    for (int i = 0; i < num_threads; ++i) {
        threads.emplace_back(workerThread, server, port, ops_per_thread, 
                           std::ref(stats), std::ref(completed), i);
    }
    
    for (auto& t : threads) {
        t.join();
    }
    
    auto end = high_resolution_clock::now();
    double total_time = duration_cast<milliseconds>(end - start).count() / 1000.0;
    
    std::cout << "\nResults:" << std::endl;
    std::cout << "Total time: " << total_time << " seconds" << std::endl;
    std::cout << "Throughput: " << (num_threads * ops_per_thread / total_time) << " ops/sec" << std::endl;
    std::cout << std::endl;
    
    stats.print();
    
    return 0;
}
