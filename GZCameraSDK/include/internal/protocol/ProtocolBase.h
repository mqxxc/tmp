#pragma once
#include <vector>
#include <map>
#include <string>
#include <any>
#include <optional>

namespace Protocol
{
    struct ProtocolStatus
    {
    };

    struct ProtocolCapabilities
    {
    };

    class ProtocolBase
    {
    public:
        ProtocolBase(const std::map<std::string, std::any>& config = {});
        virtual ~ProtocolBase();

        //连接
        virtual int connect(const std::map<std::string, std::any>& config = {}) = 0;
        virtual int disconnect() { return -1; };
        int reConnect();
        inline bool isConnect() { return m_bConnected; }

        //发送数据
        virtual int send(const char* data, size_t length){ return -1; }
        virtual int send(const uint8_t* data, size_t length){ return -1; }
        virtual int send(const std::vector<char>& data) { return send(data.data(), data.size()); }
        virtual int send(const std::vector<uint8_t>& data) { return send(data.data(), data.size()); }

        //读取数据
        virtual std::optional<std::vector<char*>> receive(size_t size) = 0;

        //协议能力
        virtual ProtocolCapabilities capabilities() const = 0;

        //当前状态
        inline const ProtocolStatus curStatus() const { return m_curStatus; }

        //设置配置，设置后会断开之前的连接
        virtual void setProtocolConfig(const std::map<std::string, std::any>& config);

    protected:
        bool m_bConnected = false;
        ProtocolStatus m_curStatus;
    };
}