#include "consistent_hash.hpp"
#include <sstream>
#include <algorithm>
#include <set>

namespace dkv {

static inline uint32_t murmur3_32(const std::string& key) {
    const uint32_t c1 = 0xcc9e2d51;
    const uint32_t c2 = 0x1b873593;
    const uint32_t seed = 0x5f3759df;
    
    uint32_t h = seed;
    const uint8_t* data = reinterpret_cast<const uint8_t*>(key.data());
    const int nblocks = key.size() / 4;
    
    const uint32_t* blocks = reinterpret_cast<const uint32_t*>(data);
    for (int i = 0; i < nblocks; i++) {
        uint32_t k = blocks[i];
        k *= c1;
        k = (k << 15) | (k >> 17);
        k *= c2;
        h ^= k;
        h = (h << 13) | (h >> 19);
        h = h * 5 + 0xe6546b64;
    }
    
    const uint8_t* tail = data + nblocks * 4;
    uint32_t k = 0;
    switch (key.size() & 3) {
        case 3: k ^= tail[2] << 16; [[fallthrough]];
        case 2: k ^= tail[1] << 8; [[fallthrough]];
        case 1: k ^= tail[0];
                k *= c1;
                k = (k << 15) | (k >> 17);
                k *= c2;
                h ^= k;
    }
    
    h ^= key.size();
    h ^= h >> 16;
    h *= 0x85ebca6b;
    h ^= h >> 13;
    h *= 0xc2b2ae35;
    h ^= h >> 16;
    
    return h;
}

ConsistentHash::ConsistentHash(size_t virtual_nodes)
    : virtual_nodes_(virtual_nodes) {}

void ConsistentHash::addNode(std::shared_ptr<Node> node) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    nodes_[node->id] = node;
    
    for (size_t i = 0; i < virtual_nodes_; ++i) {
        std::string vnode_key = getVirtualNodeKey(node->id, i);
        uint32_t hash_val = hash(vnode_key);
        ring_[hash_val] = node;
    }
}

void ConsistentHash::removeNode(const std::string& node_id) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = nodes_.find(node_id);
    if (it == nodes_.end()) {
        return;
    }
    
    for (size_t i = 0; i < virtual_nodes_; ++i) {
        std::string vnode_key = getVirtualNodeKey(node_id, i);
        uint32_t hash_val = hash(vnode_key);
        ring_.erase(hash_val);
    }
    
    nodes_.erase(it);
}

std::shared_ptr<Node> ConsistentHash::getNode(const std::string& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (ring_.empty()) {
        return nullptr;
    }
    
    uint32_t hash_val = hash(key);
    auto it = ring_.lower_bound(hash_val);
    
    if (it == ring_.end()) {
        it = ring_.begin();
    }
    
    return it->second;
}

std::vector<std::shared_ptr<Node>> ConsistentHash::getReplicaNodes(
    const std::string& key, size_t n) const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    std::vector<std::shared_ptr<Node>> replicas;
    if (ring_.empty()) {
        return replicas;
    }
    
    uint32_t hash_val = hash(key);
    auto it = ring_.lower_bound(hash_val);
    
    if (it == ring_.end()) {
        it = ring_.begin();
    }
    
    std::set<std::string> seen_nodes;
    auto start_it = it;
    
    while (replicas.size() < n && seen_nodes.size() < nodes_.size()) {
        if (seen_nodes.find(it->second->id) == seen_nodes.end()) {
            replicas.push_back(it->second);
            seen_nodes.insert(it->second->id);
        }
        
        ++it;
        if (it == ring_.end()) {
            it = ring_.begin();
        }
        
        if (it == start_it && !replicas.empty()) {
            break;
        }
    }
    
    return replicas;
}

std::vector<std::shared_ptr<Node>> ConsistentHash::getAllNodes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    std::vector<std::shared_ptr<Node>> result;
    result.reserve(nodes_.size());
    
    for (const auto& pair : nodes_) {
        result.push_back(pair.second);
    }
    
    return result;
}

size_t ConsistentHash::getNodeCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return nodes_.size();
}

uint32_t ConsistentHash::hash(const std::string& key) const {
    return murmur3_32(key);
}

std::string ConsistentHash::getVirtualNodeKey(const std::string& node_id, size_t index) const {
    std::ostringstream oss;
    oss << node_id << "#" << index;
    return oss.str();
}

}
