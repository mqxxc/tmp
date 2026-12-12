#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace gzd
{
    namespace sys
    {
        // 中断时回调
        using InterrupCallback = std::function<void()>;

        class Interruption
        {
        public:
            Interruption();
            ~Interruption();

            /**
             * @brief 注册uio设备中断时回调函数 回调函数中不应做耗时操作
             *
             * @param uioPath uio设备路径
             * @param enable 中断使能
             * @param fun 中断回调函数
             * @return true 注册成功
             * @return false 注册失败
             */
            bool registerUIO(const std::string& uioPath, bool enable = false,
                             InterrupCallback fun = nullptr);

            /**
             * @brief 开始监听中断事件
             *
             * @return true 开始监听成功
             * @return false 开始监听失败
             */
            bool startListen();

            /**
             * @brief 停止当前所有中断监听
             * 
             * @param closeUio 关闭 uio设备并清理注册信息
             */
            void stop(bool closeUio = true);

        public:
        private:
            // 中断线程监听函数
            static void* interruptUioMonitor(void* userData);

        private:
            struct uio_int_info
            {
                int32_t uio_fd;       // uio设备句柄
                int index;            // 序号
                int is_valid;         // 有效标志位
                int enable = 0;       // 中断使能标志 0:不能 1:能
                InterrupCallback fun; // 中断回调函数
            };

        private:
            std::vector<uio_int_info> m_uioInfos; // uio设备信息
            unsigned long int m_pthread = 0;      // 中断监听线程句柄
            std::atomic_bool m_run;               // 中断监听线程运行标志
            static int s_epfd; // epoll句柄
        };
    } // namespace sys
} // namespace gzd