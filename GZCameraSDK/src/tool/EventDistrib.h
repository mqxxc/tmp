#pragma once
#include <functional>
#include <list>
#include <thread>
#include <condition_variable>
#include <any>


namespace Tool
{
    class EventPack
    {
    public:
        EventPack() = default;
        EventPack(const EventPack& other);
        EventPack(EventPack&& other);
        EventPack(int type, std::any&& data);
        EventPack(int type, const std::any& data = {});
        virtual ~EventPack() = default;

    public:

        virtual int eventType() const;
        virtual const std::any& userData() const;

        template<typename T>
        T* userData() const;

    public:
        void operator=(const EventPack& other);
        void operator=(EventPack&& other);

    protected:
        int m_eventType;
        std::any m_userData;
    };

    using EventDealWithFun = std::function<void(EventPack*)>;

    class EventDistrib
    {
    public:
        EventDistrib() = default;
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
        std::atomic<bool> m_runing = false;
        std::thread m_eventDistribution;
        std::condition_variable m_distributionCV;
        std::mutex m_distributionMutex;

        std::list<EventPack> m_eventList;

        EventDealWithFun m_eventBackCall = nullptr;
    };
}