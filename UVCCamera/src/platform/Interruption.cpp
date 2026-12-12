#include "platform/Interruption.h"

#include <cstdint>
#include <fcntl.h>
#include <iostream>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/epoll.h>
#include <unistd.h>

namespace gzd
{
    namespace sys
    {
        // 中断使能函数
        static void en_irq(int fd, int is_enable)
        {
            int enirq = is_enable;
            write(fd, &enirq, sizeof(enirq));
        }

        ////////////////////// Interruption ////////////////////////

        int Interruption::s_epfd = -1;

        Interruption::Interruption() { m_uioInfos.reserve(8); }

        Interruption::~Interruption() { stop(); }

        bool Interruption::registerUIO(const std::string& uioPath, bool enable,
                                       InterrupCallback fun)
        {
            if (s_epfd < 0)
            {
                s_epfd = epoll_create(256); // just give a non-zero number is ok
                if (s_epfd < 0)
                {
                    perror("epoll_create err");
                    return false;
                }
            }

            static uint16_t index = 0;
            m_uioInfos.emplace_back(uio_int_info{});

            auto& uioInfo = m_uioInfos.back();
            uioInfo.fun = std::move(fun);

            struct epoll_event ev;

            uioInfo.uio_fd = open(uioPath.c_str(), O_RDWR);
            if (uioInfo.uio_fd <= 0)
            {
                perror("open err");
                return false;
            }

            en_irq(uioInfo.uio_fd, enable);
            uioInfo.index = index++;
            uioInfo.is_valid = 1;
            ev.data.fd = uioInfo.uio_fd;
            ev.data.ptr = &uioInfo;
            ev.events = EPOLLIN | EPOLLET; // or EPOLLLT
            epoll_ctl(s_epfd, EPOLL_CTL_ADD, uioInfo.uio_fd, &ev);
            return true;
        }

        bool Interruption::startListen()
        {
            m_run = true;
            int res =
                pthread_create(&m_pthread, NULL, interruptUioMonitor, this);

            if (res != 0)
            {
                std::cout << "pthread_create error! errno:" << errno
                          << std::endl;
                m_run = false;
                return false;
            }

            return true;
        }

        void* Interruption::interruptUioMonitor(void* userData)
        {
            auto obj = static_cast<Interruption*>(userData);
            if (obj == nullptr)
            {
                return nullptr;
            }

            struct epoll_event events[20];
            int nfds;
            uint32_t uio_int_happen_cnt = 0;
            while (obj->m_run)
            {
                nfds = epoll_wait(s_epfd, events, 20,
                                  500); // final param is timeout_ms

                for (int i = 0; i < nfds; ++i)
                {
                    int idx = -1;
                    auto uioInfo =
                        static_cast<uio_int_info*>(events[i].data.ptr);
                    if (uioInfo == nullptr)
                    {
                        printf("unknown index.\n");
                    }
                    idx = uioInfo->uio_fd;

                    read(events[i].data.fd, &uio_int_happen_cnt,
                         sizeof(uio_int_happen_cnt));
                    en_irq(events[i].data.fd, 1);

                    // 分发事件
                    if (obj->m_uioInfos.size() > idx)
                    {
                        auto uioInfo = obj->m_uioInfos[idx];
                        if (uioInfo.is_valid && uioInfo.fun != nullptr)
                        {
                            uioInfo.fun();
                        }
                    }
                }
            }
            return nullptr;
        }

        void Interruption::stop(bool closeUio)
        {
            // 停止线程
            m_run = false;
            void* res;
            if (pthread_join(m_pthread, &res) == 0 && closeUio)
            {
                for (auto& it : m_uioInfos)
                {
                    close(it.uio_fd);
                }
                m_uioInfos.clear();
                m_pthread = 0;
            }
        }
    } // namespace sys
} // namespace gzd