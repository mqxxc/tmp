#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace gzs
{
    namespace app
    {
        /**
         * @brief 负责与映射的寄存器交互
         *
         */
        class MmapRegisterBackend
        {
        public:
            MmapRegisterBackend() = default;
            ~MmapRegisterBackend() = default;
            MmapRegisterBackend(const MmapRegisterBackend&) = delete;
            MmapRegisterBackend(MmapRegisterBackend&&) = delete;

            /**
             * @brief 以给定的信息打开寄存器地址映射
             *
             * @param device 设备地址
             * @param base 映射基准地址
             * @param size 映射总长度
             */
            bool open(const std::string& device, uint64_t base, size_t size);

            /**
             * @brief 关闭映射并释放资源
             *
             */
            void close();

            /**
             * @brief 当前映射是否打开
             *
             * @return true
             * @return false
             */
            bool isOpen() const;

            /**
             * @brief 返回打开映射时输入的映射长度
             *
             * @return std::uint32_t
             */
            std::uint32_t size() const;

        public:
            /**
             * @brief 根据指定的偏移量读取值
             * 
             * @param offset 对标映射地址偏移值 一般的要求(映射地址 + offset) % width == 0
             * @param value 接收值缓冲
             * @param width 寄存器位数/8
             * @return true 读取成功
             * @return false 读取失败
             */
            bool read(uint32_t offset, uint32_t& value, uint8_t width = 4);

            /**
             * @brief 写入指定偏移位置以给定的值
             * 
             * @param offset 对标映射地址偏移值 一般的要求(映射地址 + offset) % width == 0
             * @param value 欲写u的值
             * @param width 寄存器位数/8
             * @return true 写入成功
             * @return false 写入失败
             */
            bool write(uint32_t offset, uint32_t value, uint8_t width = 4);

            /**
             * @brief 从任意合法位置读取寄存器值
             * 
             * @param offset 对标映射地址偏移值
             * @param out 读取值存放缓冲区
             * @param length 读取长度
             * @param width 寄存器位数 / 8
             * @return true 读取成功
             * @return false 读取失败
             */
            bool readBytes(uint32_t offset, uint8_t* out, size_t length,
                           uint8_t width = 4);

            /**
             * @brief 从任意合法位置写入寄存器数据
             * 
             * @param offset 对标映射地址偏移值
             * @param data 欲写入数据
             * @param length 欲写入数据长度
             * @param width 寄存器位数 / 8
             * @return true 写入寄存器成功
             * @return false 写入寄存器失败
             */
            bool writeBytes(uint32_t offset, const uint8_t* data, size_t length,
                            uint8_t width = 4);

        private:
            /**
             * @brief 计算写入或读取位置
             * 
             * @param offset 偏移位置
             * @param width 寄存器位数 / 8
             * @return volatile* 开始操作的位置指针
             */
            volatile uint8_t* pointer(uint32_t offset, uint8_t width) const;

        protected:
            int m_devMemFd = -1; // 设备句柄

            volatile uint8_t* m_mmapAddr = nullptr; // 映射首地址
            uint32_t m_mmapLen = 0;                 // 映射地址页对齐后开辟长度
            uint32_t m_pageOffset = 0; // 映射地址页向上对其后偏移量
            uint32_t m_mmapSize = 0;   // 映射总长度
        };
    } // namespace app
} // namespace gzs