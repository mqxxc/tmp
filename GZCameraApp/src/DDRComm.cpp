#include "include/DDRComm.h"

namespace gzs::app 
{
    std::vector<uint8_t> DDRComm::readValue(uint32_t address, uint32_t len)
    {
        // TODO 实现实现DDR读取数据操作
    }

    int DDRComm::writeValue(uint32_t address, const std::vector<uint8_t>& value)
    {
        // TODO 实现实现DDR写入数据操作
    }
}