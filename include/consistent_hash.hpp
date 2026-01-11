#ifndef CONSISTENT_HASH_HPP
#define CONSISTENT_HASH_HPP

#include <map>
#include <string>
#include <vector>
#include <memory>
#include <mutex>

namespace dkv {

struct Node {
    std::string id;
    std::string address;
    uint16_t port;
    
    Node(const std::string& id, const std::string& addr, uint16_t p)
        : id(id), address(addr), port(p) {}
};

class ConsistentHash {
public:
    explicit ConsistentHash(size_t virtual_nodes = 256);
    void addNode(std::shared_ptr<Node> node);
    void removeNode(const std::string& node_id);
    std::shared_ptr<Node> getNode(const std::string& key) const;
    std::vector<std::shared_ptr<Node>> getReplicaNodes(const std::string& key, size_t n) const;
    std::vector<std::shared_ptr<Node>> getAllNodes() const;
    size_t getNodeCount() const;
    size_t getVirtualNodeCount() const { return virtual_nodes_; }
    
private:
    uint32_t hash(const std::string& key) const;
    std::string getVirtualNodeKey(const std::string& node_id, size_t index) const;
    
    size_t virtual_nodes_;
    mutable std::mutex mutex_;
    std::map<uint32_t, std::shared_ptr<Node>> ring_;
    std::map<std::string, std::shared_ptr<Node>> nodes_;
};

}

#endif
