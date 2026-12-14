#pragma once
#include <atomic>
#include <condition_variable>
#include <functional>
#include <list>
#include <thread>


#if __cplusplus >= 201703L
#include <any>
#endif

namespace Tool
{
    class EventPack
    {
    public:
        EventPack() = default;
        EventPack(const EventPack& other);
        EventPack(EventPack&& other);
#if __cplusplus >= 201703L
        EventPack(int type, std::any&& data);
        EventPack(int type, const std::any& data = {});
#endif
        virtual ~EventPack() = default;

    public:
        virtual int eventType() const;

#if __cplusplus >= 201703L
        virtual const std::any& userData() const;

        template <typename T>
        T* userData() const
        {
            return std::any_cast<T>(&m_userData);
        }
#endif

    public:
        void operator=(const EventPack& other);
        void operator=(EventPack&& other);

    protected:
        int m_eventType;
#if __cplusplus >= 201703L
        std::any m_userData;
#endif
    };

    using EventDealWithFun = std::function<void(EventPack*)>;

    class EventDistrib
    {
    public:
        EventDistrib();
        ~EventDistrib();

    public:
        void start(EventDealWithFun fun);
        void stop();

        void posEvent(EventPack&& ev);
        void clearEventList();

    private:
        void eventDistributionThread();
        bool WaitPop(EventPack& ev);

    private:
        std::atomic<bool> m_runing;
        std::thread m_eventDistribution;
        std::condition_variable m_distributionCV;
        std::mutex m_distributionMutex;

        std::list<EventPack> m_eventList;

        EventDealWithFun m_eventBackCall = nullptr;
    };
} // namespace Tool