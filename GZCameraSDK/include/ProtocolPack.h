#pragma once
#include <vector>
#include <functional>

namespace gzs::dev 
{
    /**
     * @brief 负责解释原始数据或者将数据转化为原始数据
     * 
     */
    class ProtocolPack
    {
    public:
        ProtocolPack() = default;

        /**
         * @brief 将数据委托构造函数
         * 
         * @param data 原始数据指针
         * @param length 原始数据长度
         * @param destruct 当需要释放数据的时候调用的回调
         */
        ProtocolPack(uint8_t* data, size_t length, std::function<void(uint8_t*)> destruct) {}
        virtual ~ProtocolPack() = default;

    public:
        /**
         * @brief 拷贝数据到本类中无需保活
         * 
         * @param data 原始数据
         */
        virtual void fromData(const std::vector<uint8_t>& data) = 0;

        /**
         * @brief 将原始数据委托给本类，原始数据生命周期由本类控制
         * 
         * @param data 原始数据
         * @param length 原始数据长度
         * @param destruct 当需要释放数据的时候调用的回调
         */
        virtual void fromData(uint8_t* data, size_t length, std::function<void(uint8_t*)> destruct) = 0;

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
    };
}