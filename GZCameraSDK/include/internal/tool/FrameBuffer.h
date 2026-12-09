#pragma once

#include "include/CameraParams.h"

#include <cstdint>
#include <mutex>
#include <vector>

namespace Tool
{
    constexpr uint16_t c_defaultMaxNode = 16;
    /**
     * @brief 图像环形缓冲区
     * // TODO 当前仅提供了管理的职责，并是不是真正意义上缓冲区，内存开辟以及释放由外部管理
     * 后续可优化成根据实际图像大小开辟缓冲区，连续的或者不连续的两种可选
     */
    class FrameBuffer
    {
    public:
        FrameBuffer() = default;
        ~FrameBuffer() = default;
    
    public:
        /**
         * @brief Set the Max Image Node Count object
         * 
         * @param count 最大数
         */
        void setMaxImageNodeCount(uint16_t count);

        /**
         * @brief 当前是否存在有效帧
         * 
         * @return true 不存在有效帧
         * @return false 存在有效帧
         */
        bool empty();

        /**
         * @brief 清理所有节点
         * 
         */
        void clear();
    
    public:

        /**
         * @brief 获取指定队列索引位置的帧数据指针 需配合tryGetMutex锁操作否则可能会出现未知行为
         * 
         * @param index 欲读取帧数据索引
         * @param outFrame 输出缓冲区指定帧指针
         * @return int MV_OK:成功 其他:失败
         */
        int read(uint16_t index, MV_FRAME_OUT* outFrame);

        /**
         * @brief 弹出一帧数据(会执行拷贝)
         * 
         * @param outFrame 接收数据
         * @return int MV_OK:成功 其他:失败
         */
        int pop(MV_FRAME_OUT& outFrame);

        /**
         * @brief 将图像数移动到缓冲中管理,函数内部会置空
         *
         * @param outFrame 压入的帧数据
         * @return int MV_OK:成功 其他:未知错误
         */
        int push(MV_FRAME_OUT& frame);

        /**
         * @brief 尝试获取锁
         * 
         * @return int MV_OK:成功 其他:错误
         */
        int tryGetMutex();

        /**
         * @brief 阻塞直至获取锁
         * 
         */
        void getMutex();

        /**
         * @brief 释放由tryGetMutex获取的锁
         * 
         */
        void releaseMutex();

    protected:
        std::mutex m_nodeMutex;                         // buuffer锁
        std::vector<MV_FRAME_OUT> m_imageBuffer;        // 实际图像数据buffer, 最大数据长度由.size()决定
        uint16_t m_headIndex = 0;                       // 头部指针
        uint16_t m_tailIndex = 0;                       // 尾部指针
        uint16_t m_effectiveLen = 0;                    // 有效数据长度
        bool m_tryMutex = false;
    };
}