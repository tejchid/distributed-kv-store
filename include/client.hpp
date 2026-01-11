#ifndef CLIENT_HPP
#define CLIENT_HPP

#include <string>
#include <optional>
#include <vector>
#include <cstdint>

namespace dkv {

class Client {
public:
    Client(const std::string& server_address, uint16_t server_port);
    ~Client();
    
    bool put(const std::string& key, const std::string& value);
    std::optional<std::string> get(const std::string& key);
    bool remove(const std::string& key);
    bool ping();
    void setTimeout(int seconds);
    
private:
    bool sendRequest(const std::string& request, std::string& response);
    
    std::string server_address_;
    uint16_t server_port_;
    int timeout_seconds_;
};

}

#endif
