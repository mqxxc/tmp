#pragma once
#include <mutex>
#include <any>

namespace Tool
{
    class SyncEvent
    {
    public:
        SyncEvent(bool manualReset = false, bool initialState = false);
        ~SyncEvent();

        void setEvent(int state);

        void resetEvent();

        /**
         * @brief 等待同步事件或者超时
         * 
         * @param milliseconds 超时时间 0:永不超时
         * @return int -1:超时 其他:setEvent中的值
         */
        int wait(int milliseconds);

        /**
         * @brief 设置自定义数据
         * 
         * @param data 
         */
        void setUserData(std::any&& data);

        /**
         * @brief 获取设置的自定义数据
         * 
         * @tparam T 转化类型
         * @return T* 结果指针需要判空
         */
        template<typename T>
        T* getUserData()
        {
            return std::any_cast<T>(&m_userData);
        }

    private:
        mutable std::mutex m_mutex;             // 互斥量
        std::condition_variable m_cv;           // 条件变量
        bool m_manualReset {false};             // 手工复位标志
        bool m_signaled {false};                // 是否有信号
        int m_eventState = 0;                   // 同步结束后的状态
        std::any m_userData;                    // 自定义额外数据
    };
}