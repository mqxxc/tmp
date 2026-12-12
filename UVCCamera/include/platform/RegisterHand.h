#pragma once
#include <cstdint>
#include <vector>

namespace gzs
{
    namespace app
    {
        /**
         * @brief 负责与映射的寄存器交互
         *
         */
        class RegisterHand
        {
        public:
            RegisterHand() = default;
            ~RegisterHand() = default;

            /**
             * @brief 初始化寄存器地址映射
             *
             */
            void initMmap();

            /**
             * @brief 读映射寄存器指定位置以及指定长度的数据
             *
             * @param address 指定地址 (地址按字节数)
             * @param len 欲读取数长度(一般小于等于寄存器宽度)
             * @return std::vector<uint8_t> 成功返回对应数，失败返回空数据
             */
            std::vector<uint8_t> readValue(uint32_t address, uint16_t len);

            /**
             * @brief 向指定位置写入数据
             *
             * @param address 写入数据位置 (地址按字节数)
             * @param value 写入数据,长度由value.size()提供
             * (长度一般小于等于寄存器宽度)
             * @return int 错误码,0:成功,其他:对应错误
             */
            int writeValue(uint32_t address, const std::vector<uint8_t>& value);

        protected:
        };
    } // namespace app
} // namespace gzs