#ifndef STORAGE_HPP
#define STORAGE_HPP

#include <string>
#include <unordered_map>
#include <shared_mutex>
#include <optional>
#include <chrono>
#include <vector>
#include <mutex>

namespace dkv {

struct Value {
    std::string data;
    uint64_t version;
    std::chrono::system_clock::time_point timestamp;
    
    Value() : version(0), timestamp(std::chrono::system_clock::now()) {}
    Value(const std::string& d, uint64_t v) 
        : data(d), version(v), timestamp(std::chrono::system_clock::now()) {}
};

class Storage {
public:
    Storage() = default;
    bool put(const std::string& key, const std::string& value, uint64_t version);
    std::optional<Value> get(const std::string& key) const;
    bool remove(const std::string& key);
    bool exists(const std::string& key) const;
    std::vector<std::string> getAllKeys() const;
    size_t size() const;
    void clear();
    
private:
    mutable std::shared_mutex mutex_;
    std::unordered_map<std::string, Value> store_;
};

}

#endif
