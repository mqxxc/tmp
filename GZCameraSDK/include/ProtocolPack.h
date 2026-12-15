#pragma once
#include <cstdint>
#include <vector>

namespace gzs
{
    namespace dev
    {
        /**
         * @brief 负责解释原始数据或者将数据转化为原始数据
         *
         */
        class ProtocolPack
        {
        public:
            ProtocolPack() = default;
            virtual ~ProtocolPack() = default;

        public:
            /**
             * @brief 拷贝数据到本类中无需保活
             *
             * @param data 原始数据
             */
            virtual void fromData(const std::vector<uint8_t>& data) = 0;

            /**
             * @brief 将原始数据移动到本类 原始数据生命周期由本类控制
             *
             * @param data 原始数据
             */
            virtual void fromData(std::vector<uint8_t>&& data) = 0;

            /**
             * @brief
             * 仅拥有数据指针,做临时解析视图，外部释放data之后再调用本类行为未知
             *
             * @param data 原始数据指针
             * @param len 原始数据长度
             */
            virtual void fromData(const uint8_t* data, size_t len) = 0;

            /**
             * @brief 将本类所有参数转化为二进制数据并返回数据
             *
             * @return std::vector<uint8_t> 转化成的数据
             */
            virtual std::vector<uint8_t> toData() const = 0;

            /**
             * @brief 返回数据指针
             *
             * @return uint8_t*
             */
            virtual uint8_t* data() = 0;

            /**
             * @brief data()函数的const版本
             *
             * @return const uint8_t*
             */
            virtual const uint8_t* data() const = 0;

            /**
             * @brief 返回包数据长度
             *
             * @return size_t
             */
            virtual size_t dataLength() const = 0;

            /**
             * @brief 清理数据
             *
             */
            virtual void clear() = 0;

        public:
            /**
             * @brief 当前是否是一个有效包
             *
             * @return true 是有效的
             * @return false 当前是无效包
             */
            virtual bool isValid() const = 0;
        };
    } // namespace dev
} // namespace gzs