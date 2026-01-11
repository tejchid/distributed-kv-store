#include "client.hpp"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <sstream>

namespace dkv {

Client::Client(const std::string& server_address, uint16_t server_port)
    : server_address_(server_address)
    , server_port_(server_port)
    , timeout_seconds_(5) {
}

Client::~Client() {
}

void Client::setTimeout(int seconds) {
    timeout_seconds_ = seconds;
}

bool Client::sendRequest(const std::string& request, std::string& response) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        return false;
    }
    
    struct sockaddr_in serv_addr;
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(server_port_);
    
    if (inet_pton(AF_INET, server_address_.c_str(), &serv_addr.sin_addr) <= 0) {
        close(sock);
        return false;
    }
    
    struct timeval timeout;
    timeout.tv_sec = timeout_seconds_;
    timeout.tv_usec = 0;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    
    if (connect(sock, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        close(sock);
        return false;
    }
    
    send(sock, request.c_str(), request.size(), 0);
    
    char buffer[4096];
    ssize_t bytes_read = recv(sock, buffer, sizeof(buffer) - 1, 0);
    
    close(sock);
    
    if (bytes_read <= 0) {
        return false;
    }
    
    buffer[bytes_read] = '\0';
    response = std::string(buffer, bytes_read);
    
    return true;
}

bool Client::put(const std::string& key, const std::string& value) {
    std::ostringstream oss;
    oss << "PUT\n" << key << "\n" << "0\n" << value << "\n";
    
    std::string response;
    if (!sendRequest(oss.str(), response)) {
        return false;
    }
    
    return response.substr(0, 2) == "OK";
}

std::optional<std::string> Client::get(const std::string& key) {
    std::ostringstream oss;
    oss << "GET\n" << key << "\n";
    
    std::string response;
    if (!sendRequest(oss.str(), response)) {
        return std::nullopt;
    }
    
    std::istringstream iss(response);
    std::string status;
    std::getline(iss, status);
    
    if (status != "OK") {
        return std::nullopt;
    }
    
    std::string value;
    std::getline(iss, value);
    
    return value;
}

bool Client::remove(const std::string& key) {
    std::ostringstream oss;
    oss << "DELETE\n" << key << "\n";
    
    std::string response;
    if (!sendRequest(oss.str(), response)) {
        return false;
    }
    
    return response.substr(0, 2) == "OK";
}

bool Client::ping() {
    std::string request = "PING\n\n";
    std::string response;
    
    if (!sendRequest(request, response)) {
        return false;
    }
    
    return response.substr(0, 2) == "OK";
}

}
