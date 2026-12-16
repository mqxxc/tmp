#include "tool/FrameBuffer.h"

#include "include/MvErrorDefine.h"

#include "MemoryPool.h"

namespace Tool
{
    FrameBuffer::FrameBuffer(uint32_t unitImageSize)
    {
        gzs::utl::MemoryPool::Options potions;
        if(unitImageSize != 0)
        {
            potions.chunkSize = unitImageSize * 4;
        }
        
        m_memoryPool = new gzs::utl::MemoryPool(potions);
    }

    FrameBuffer::~FrameBuffer()
    {
        if(m_memoryPool != nullptr)
        {
            m_memoryPool->releaseAll();
            delete m_memoryPool;
        }
    }

    void FrameBuffer::setMaxImageNodeCount(uint16_t count)
    {
        m_nodeMutex.lock();

        clear();
        m_nodeList.resize(count);

        m_nodeMutex.unlock();
    }

    bool FrameBuffer::empty()
    {
        std::lock_guard<std::mutex> lock(m_nodeMutex);

        return m_effectiveLen == 0;
    }

    void FrameBuffer::clear()
    {
        m_nodeMutex.lock();

        m_effectiveLen = 0;
        m_headIndex = 0;
        m_tailIndex = 0;

        for(auto& it : m_nodeList)
        {
            m_memoryPool->deallocate(it.pBufAddr);
        }
        m_nodeList.clear();

        m_nodeMutex.unlock();
    }

    int FrameBuffer::read(uint16_t index, MV_FRAME_OUT* outFrame)
    {
        std::lock_guard<std::mutex> lock(m_nodeMutex);

        if(index >= m_effectiveLen)
        {
            return MV_E_PARAMETER;
        }

        outFrame = &m_nodeList[m_headIndex + index];
        return  MV_OK;
    }

    int FrameBuffer::pop(MV_FRAME_OUT& outFrame)
    {
        std::lock_guard<std::mutex> lock(m_nodeMutex);

        if(m_effectiveLen == 0)
        {
            return MV_E_NOOUTBUF;
        }

        // 移动数据
        outFrame.pBufAddr = m_nodeList[m_headIndex].pBufAddr;
        outFrame.stFrameInfo = std::move(m_nodeList[m_headIndex].stFrameInfo);
        memcpy(outFrame.nRes, m_nodeList[m_headIndex].nRes, sizeof(outFrame.nRes));

        // 移动索引
        ++m_headIndex;
        if(m_headIndex >= m_nodeList.size())
        {
            m_headIndex %= m_nodeList.size();
        }
        --m_effectiveLen;

        return MV_OK;
    }

    void FrameBuffer::releaseFrame(const MV_FRAME_OUT& frame)
    {
        m_memoryPool->deallocate(frame.pBufAddr);
    }

    int FrameBuffer::push(const MV_FRAME_OUT& frame)
    {
        std::lock_guard<std::mutex> lock(m_nodeMutex);

        if(m_effectiveLen == 0)
        {
            return MV_E_NOOUTBUF;
        }

        if(m_effectiveLen == m_nodeList.size())
        {// 当前缓冲区已经满了,将队头的数据丢弃

            delete[] m_nodeList[m_headIndex].pBufAddr;

            ++m_headIndex;
            if(m_headIndex >= m_nodeList.size())
            {
                m_headIndex %= m_nodeList.size();
            }
            --m_effectiveLen;
        }

        // 转移数据
        uint16_t tmpTail = m_tailIndex + 1;
        if(tmpTail >= m_nodeList.size())
        {
            tmpTail %= m_nodeList.size();
        }

        auto& node = m_nodeList[tmpTail];
        node.pBufAddr = static_cast<uint8_t*>(m_memoryPool->allocate(frame.stFrameInfo.nFrameLenEx));
        memcpy(node.pBufAddr, frame.pBufAddr, frame.stFrameInfo.nFrameLenEx);

        m_nodeList[tmpTail].stFrameInfo = frame.stFrameInfo;
        memcpy(m_nodeList[tmpTail].nRes, frame.nRes, sizeof(frame.nRes));

        // 移动索引
        m_tailIndex = tmpTail;
        ++m_effectiveLen;

        return MV_OK;
    }

    int FrameBuffer::tryGetMutex()
    {
        if(m_nodeMutex.try_lock())
        {
            m_tryMutex = true;
            return MV_OK;
        }

        return MV_E_RESOURCE;
    }

    void FrameBuffer::getMutex()
    {
        m_nodeMutex.lock();
    }

    void FrameBuffer::releaseMutex()
    {
        if(m_tryMutex)
        {
            m_tryMutex = false;
            m_nodeMutex.unlock();
        }
    }
}