#include "include/internal/tool/SyncEvent.h"

namespace Tool
{
    SyncEvent::SyncEvent(bool manualReset, bool initialState)
    {
        m_manualReset = manualReset;

        m_signaled = initialState;
    }

    SyncEvent::~SyncEvent()
    {
        setEvent(-1);
    }

    void SyncEvent::setEvent(int state)
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_signaled = true;
        if (m_manualReset) {
            m_cv.notify_all(); // 通知所有等待的线程
        } else {
            m_cv.notify_one(); // 通知一个等待的线程
        }
        m_eventState = state;
    }

    void SyncEvent::resetEvent()
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_signaled = false;
    }

    int SyncEvent::wait(int milliseconds)
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        bool status = true;
        if(milliseconds != 0)
        {
            status = m_cv.wait_for(lock, std::chrono::milliseconds(milliseconds), [this]() {
                return m_signaled; 
            });
        }
        else 
        {
            m_cv.wait(lock, [this]() {
                return m_signaled; 
            });
        }

        if (status && !m_manualReset) {
            m_signaled = false; // 自动复位模式下，重置状态
        }
        
        return status ? m_eventState : -1;
    }

    void SyncEvent::setUserData(std::any&& data)
    {
        m_userData = std::move(data);
    }

    template<typename T>
    T* SyncEvent::getUserData()
    {
        return std::any_cast<T>(m_userData);
    }
}