#pragma once
#include <cstdint>
#include <vector>

namespace gzs::app 
{
    /**
     * @brief 负责与DDR进行交互
     * 
     */
    class DDRComm
    {
    public:
        DDRComm() = default;
        ~DDRComm() = default;

        /**
         * @brief 读DDR指定位置以及指定长度的数据
         * 
         * @param address 指定地址
         * @param len 欲读取数长度
         * @return std::vector<uint8_t> 成功返回对应数，失败返回空数据
         */
        std::vector<uint8_t> readValue(uint32_t address, uint32_t len);

        /**
         * @brief 向指定位置写入数据
         * 
         * @param address 写入数据位置
         * @param value 写入数据,长度由value.size()提供
         * @return int 错误码,0:成功,其他:对应错误
         */
        int writeValue(uint32_t address, const std::vector<uint8_t>& value);

    protected:
    };
}