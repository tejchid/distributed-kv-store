#include "storage.hpp"

namespace dkv {

bool Storage::put(const std::string& key, const std::string& value, uint64_t version) {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    auto it = store_.find(key);
    if (it != store_.end() && it->second.version >= version) {
        return false;
    }
    
    store_[key] = Value(value, version);
    return true;
}

std::optional<Value> Storage::get(const std::string& key) const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    
    auto it = store_.find(key);
    if (it == store_.end()) {
        return std::nullopt;
    }
    
    return it->second;
}

bool Storage::remove(const std::string& key) {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    auto it = store_.find(key);
    if (it == store_.end()) {
        return false;
    }
    
    store_.erase(it);
    return true;
}

bool Storage::exists(const std::string& key) const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    return store_.find(key) != store_.end();
}

std::vector<std::string> Storage::getAllKeys() const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    
    std::vector<std::string> keys;
    keys.reserve(store_.size());
    
    for (const auto& pair : store_) {
        keys.push_back(pair.first);
    }
    
    return keys;
}

size_t Storage::size() const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    return store_.size();
}

void Storage::clear() {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    store_.clear();
}

}
