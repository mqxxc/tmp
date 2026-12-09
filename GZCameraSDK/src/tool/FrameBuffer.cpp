#include "include/internal/tool/FrameBuffer.h"
#include "include/MvErrorDefine.h"

namespace Tool
{
    void FrameBuffer::setMaxImageNodeCount(uint16_t count)
    {
        m_nodeMutex.lock();

        m_imageBuffer.resize(count);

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

        for(auto& it : m_imageBuffer)
        {
            delete[] it.pBufAddr;
        }
        m_imageBuffer.clear();

        m_nodeMutex.unlock();
    }

    int FrameBuffer::read(uint16_t index, MV_FRAME_OUT* outFrame)
    {
        std::lock_guard<std::mutex> lock(m_nodeMutex);

        if(index >= m_effectiveLen)
        {
            return MV_E_PARAMETER;
        }

        outFrame = &m_imageBuffer[m_headIndex + index];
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
        outFrame.pBufAddr = m_imageBuffer[m_headIndex].pBufAddr;
        outFrame.stFrameInfo = std::move(m_imageBuffer[m_headIndex].stFrameInfo);
        memcpy(outFrame.nRes, m_imageBuffer[m_headIndex].nRes, sizeof(outFrame.nRes));

        // 移动索引
        ++m_headIndex;
        if(m_headIndex >= m_imageBuffer.size())
        {
            m_headIndex %= m_imageBuffer.size();
        }
        --m_effectiveLen;

        return MV_OK;
    }

    int FrameBuffer::push(MV_FRAME_OUT& frame)
    {
        std::lock_guard<std::mutex> lock(m_nodeMutex);

        if(m_effectiveLen == 0)
        {
            return MV_E_NOOUTBUF;
        }

        if(m_effectiveLen == m_imageBuffer.size())
        {// 当前缓冲区已经满了,将队头的数据丢弃

            delete[] m_imageBuffer[m_headIndex].pBufAddr;

            ++m_headIndex;
            if(m_headIndex >= m_imageBuffer.size())
            {
                m_headIndex %= m_imageBuffer.size();
            }
            --m_effectiveLen;
        }

        // 转移数据

        uint16_t tmpTail = m_tailIndex -1;
        if(tmpTail < m_headIndex)
        {// 原先无数据
            tmpTail = m_headIndex;
        }
        else if(tmpTail >= m_imageBuffer.size())
        {
            tmpTail %= m_imageBuffer.size();
        }

        m_imageBuffer[tmpTail].pBufAddr = frame.pBufAddr;
        m_imageBuffer[tmpTail].stFrameInfo = frame.stFrameInfo;
        memcpy(m_imageBuffer[tmpTail].nRes, frame.nRes, sizeof(frame.nRes));

        // 移动索引
        m_tailIndex = tmpTail;
        ++m_effectiveLen;

        // 清理传入参数
        frame.pBufAddr = nullptr;
        frame.stFrameInfo.nFrameLenEx = 0;
        frame.stFrameInfo.nFrameLen = 0;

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