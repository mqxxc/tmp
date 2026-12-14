#include "tool/EventDistrib.hpp"

namespace Tool
{
    // ---------------------- EventPack ----------------------------
#if __cplusplus >= 201703L
    EventPack::EventPack(int type, std::any&& data)
    {
        m_eventType = type;

        m_userData = data;
    }

    EventPack::EventPack(int type, const std::any& data)
    {
        m_eventType = type;

        m_userData = data;
    }

    const std::any& EventPack::userData() const
    {
        return m_userData;
    }
#endif

    EventPack::EventPack(const EventPack& other)
    {
        m_eventType = other.m_eventType;
#if __cplusplus >= 201703L
        m_userData = other.m_userData;
#endif
    }

    EventPack::EventPack(EventPack&& other)
    {
        m_eventType = other.m_eventType;
#if __cplusplus >= 201703L
        m_userData = std::move(other.m_userData);
#endif

        other.m_eventType = 0;
    }

    int EventPack::eventType() const
    {
        return m_eventType;
    }
    

    void EventPack::operator=(const EventPack& other)
    {
        m_eventType = other.m_eventType;

#if __cplusplus >= 201703L
        m_userData = other.m_userData;
#endif
    }

    void EventPack::operator=(EventPack&& other)
    {
        m_eventType = other.m_eventType;

#if __cplusplus >= 201703L
        m_userData = std::move(other.m_userData);
#endif

        other.m_eventType = 0;
    }


    // ---------------------- EventDistrib ----------------------------
    EventDistrib::EventDistrib()
    {
        m_runing = false;
    }
    
    EventDistrib::~EventDistrib()
    {
        stop();
    }

    void EventDistrib::start(EventDealWithFun fun)
    {
        stop();

        m_eventBackCall = std::move(fun);

        m_eventDistribution = std::thread(&EventDistrib::eventDistributionThread, this);
    }

    void EventDistrib::clearEventList()
    {
        m_distributionMutex.lock();

        m_eventList.clear();
        
        m_distributionMutex.unlock();
    }

    void EventDistrib::posEvent(EventPack&& ev)
    {
        m_distributionMutex.lock();

        m_eventList.push_back(std::move(ev));
        
        m_distributionMutex.unlock();

        m_distributionCV.notify_all();
    }

    void EventDistrib::eventDistributionThread()
    {
        while(m_runing)
        {
            EventPack pack;
            if (!WaitPop(pack))
                continue;

            if (m_eventBackCall)
            {
                m_eventBackCall(&pack);
            }
        }
    }

    bool EventDistrib::WaitPop(EventPack& ev)
    {
        std::unique_lock<std::mutex> lock(m_distributionMutex);

        m_distributionCV.wait(lock, [this]()
        {
            return !m_eventList.empty() || !m_runing;
        });

        if (m_eventList.empty())
            return false;

        ev = std::move(m_eventList.front());
        m_eventList.pop_front();

        return true;
    }

    void EventDistrib::stop()
    {
        clearEventList();

        m_runing = false;
        m_distributionCV.notify_all();

        if(m_eventDistribution.joinable())
        {
            m_eventDistribution.join();
        }
    }
}