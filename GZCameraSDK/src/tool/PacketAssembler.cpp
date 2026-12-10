#include "include/internal/tool/PacketAssembler.h"

#include <algorithm>
#include <iterator>

namespace Device
{
    PacketAssembler::PacketAssembler(PacketCallback fun)
    {
        m_packetCallback = fun;
    }

    void PacketAssembler::append(const uint8_t* data, size_t size)
    {
        if (data == nullptr || size == 0)
            return;

        m_buffer.insert(m_buffer.end(), data, data + size);
    }

    void PacketAssembler::reset()
    {
        m_buffer.clear();
        m_synchronized = false;
    }

    size_t PacketAssembler::bufferedSize() const
    {
        return m_buffer.size();
    }

    uint32_t PacketAssembler::readLength() const
    {
        return
            static_cast<uint32_t>(m_buffer[c_lengthOffset]) |
            (static_cast<uint32_t>(m_buffer[c_lengthOffset + 1]) << 8) |
            (static_cast<uint32_t>(m_buffer[c_lengthOffset + 2]) << 16) |
            (static_cast<uint32_t>(m_buffer[c_lengthOffset + 3]) << 24);
    }

    uint16_t PacketAssembler::readCRC16() const
    {
        return
            static_cast<uint16_t>(m_buffer[c_headCRCOffset]) |
            (static_cast<uint16_t>(m_buffer[c_lengthOffset + 1]) << 8);
    }

    uint16_t PacketAssembler::calculateCRC16(const uint8_t* data, size_t size)
    {
        uint16_t crc = 0xFFFF;

        for (size_t i = 0; i < size; ++i)
        {
            crc ^= static_cast<uint16_t>(data[i]) << 8;

            for (int j = 0; j < 8; ++j)
            {
                if (crc & 0x8000)
                    crc = static_cast<uint16_t>(
                        (crc << 1) ^ 0x1021
                    );
                else
                    crc = static_cast<uint16_t>(crc << 1);
            }
        }

        return crc;
    }

    bool PacketAssembler::validateHeader() const
    {
        uint16_t calculated = calculateCRC16(m_buffer.data(), c_headCRCOffset);

        return calculated == readCRC16();
    }

    size_t PacketAssembler::findMagic() const
    {
        std::vector<uint8_t> tmp;
        tmp.reserve(2);
        tmp[0] = cSyncCode & 0xF0;
        tmp[0] = cSyncCode & 0X0F;

        auto it = std::search(
            m_buffer.begin(),
            m_buffer.end(),
            tmp.begin(),
            tmp.end()
        );

        return static_cast<size_t>(
            std::distance(m_buffer.begin(), it)
        );
    }

    void PacketAssembler::keepMagicTail()
    {
        if (m_buffer.size() > c_cmdSyncCodeSize - 1)
        {
            m_buffer.erase(
                m_buffer.begin(),
                m_buffer.end() - (c_cmdSyncCodeSize - 1)
            );
        }
    }

    void PacketAssembler::parse()
    {
        while (true)
        {
            // =====================================
            // 1. 尚未同步：寻找合法Header
            // =====================================

            if (!m_synchronized)
            {
                if (m_buffer.size() < c_cmdSyncCodeSize)
                    return;

                size_t pos = findMagic();

                // 没有找到Magic
                if (pos == m_buffer.size())
                {
                    keepMagicTail();
                    return;
                }

                // 删除Magic前面的无效数据
                if (pos > 0)
                {
                    m_buffer.erase(m_buffer.begin(), m_buffer.begin() + pos);
                }

                // 等待完整Header
                if (m_buffer.size() < c_cmdHeaderSize)
                    return;

                /*
                // 检查TotalLength
                uint32_t totalLength = ReadLength();

                if (totalLength > MAX_PACKET_SIZE)
                {
                    // 长度非法，丢弃一个字节
                    buffer_.erase(buffer_.begin());
                    continue;
                }
                */

                // 检查Header CRC16
                if (!validateHeader())
                {
                    // CRC失败，丢弃一个字节重新同步
                    m_buffer.erase(m_buffer.begin());
                    continue;
                }

                // Header验证成功
                m_synchronized = true;
            }

            // =====================================
            // 2. 已同步：按照Length提取数据包
            // =====================================

            uint32_t totalLength = readLength();

            // 数据包还没有接收完整
            if (m_buffer.size() < totalLength)
                return;


            // 通知上层
            if(m_packetCallback != nullptr)
            {
                // 使用包装解释类交给上层使用 回调结束包数据无效
                Device::CmdProtocolPack pack;
                pack.fromData(m_buffer.data(), totalLength);
                m_packetCallback(pack);
            }

            // 移除已处理的数据
            m_buffer.erase(
                m_buffer.begin(),
                m_buffer.begin() + totalLength
            );

            // 下一个数据包需要重新验证Header
            m_synchronized = false;
        }
    }

}