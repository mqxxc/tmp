#include "MemoryPool.h"

#include <cassert>
#include <sstream>

namespace
{

    constexpr std::size_t SizeMax = (std::numeric_limits<std::size_t>::max)();

    /**
     * @brief Checks whether a value is a power of two.
     * @param value Value to test.
     * @return @c true if @p value is a non-zero power of two.
     */
    bool isPowerOfTwo(std::size_t value) noexcept
    {
        return value != 0 && (value & (value - 1)) == 0;
    }

} // namespace

namespace gzs::utl
{
    MemoryPool::MemoryPool(const Options& options) : m_options(options)
    {
        if (!isPowerOfTwo(m_options.alignment) ||
            m_options.alignment < alignof(std::max_align_t))
        {
            throw std::invalid_argument(
                "MemoryPool: alignment must be a power of two and >= "
                "alignof(std::max_align_t)");
        }
        if (m_options.chunkSize < m_options.alignment)
        {
            throw std::invalid_argument(
                "MemoryPool: chunkSize must be at least alignment");
        }
        if (m_options.minBlocksPerChunk == 0)
        {
            throw std::invalid_argument(
                "MemoryPool: minBlocksPerChunk must be at least 1");
        }

        m_headerOffset = alignUp(sizeof(BlockHeader));
        if (m_headerOffset < sizeof(BlockHeader) ||
            m_headerOffset + 1 < m_headerOffset)
        {
            throw std::bad_alloc();
        }
        m_minBlockSize = alignUp(m_headerOffset + 1);
    }

    MemoryPool::~MemoryPool()
    {
        /// A live block outliving its pool is a lifetime bug.  In debug builds,
        /// fail early instead of leaving a dangling block behind.
        assert(m_inUseBlocks == 0 && m_directInUseBlocks == 0 &&
               "MemoryPool destroyed with live blocks");
        releaseChunksLocked();
    }

    std::size_t MemoryPool::alignUp(std::size_t value) const
    {
        const std::size_t alignment = m_options.alignment;
        if (value > SizeMax - (alignment - 1))
        {
            throw std::bad_alloc();
        }
        return (value + alignment - 1) & ~(alignment - 1);
    }

    void* MemoryPool::upstreamNew(std::size_t bytes) const
    {
        return ::operator new(bytes, std::align_val_t(m_options.alignment));
    }

    void MemoryPool::upstreamDelete(void* ptr) const noexcept
    {
        if (ptr != nullptr)
        {
            ::operator delete(ptr, std::align_val_t(m_options.alignment));
        }
    }

    std::size_t MemoryPool::nextBlockSize(std::size_t needed) const
    {
        std::size_t size = m_minBlockSize;
        if (needed <= size)
        {
            return size;
        }

        /// Grow by roughly 25% so that large requests do not pay the 2x waste
        /// of a pure power-of-two allocator.  Every size is a multiple of
        /// alignment.
        while (size < needed)
        {
            std::size_t increment = size / 4;
            if (increment < m_options.alignment)
            {
                increment = m_options.alignment;
            }
            if (size > SizeMax - increment)
            {
                return alignUp(needed);
            }
            const std::size_t next = alignUp(size + increment);
            if (next <= size)
            {
                return alignUp(needed);
            }
            size = next;
        }
        return size;
    }

    void* MemoryPool::allocate(std::size_t bytes)
    {
        if (bytes == 0)
        {
            bytes = 1;
        }

        const Policy& policy = m_options.policy;

        /// Wait outside the pool mutex: a policy may block on its own condition
        /// variable and onDeallocated() must be able to wake it.
        if (policy.waitForCapacity && !policy.waitForCapacity(this, bytes))
        {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                ++m_allocationFailures;
            }
            throw Cancelled();
        }

        try
        {
            const bool pooled = !policy.usePool || policy.usePool(this, bytes);
            const AllocationSource source =
                pooled ? AllocationSource::Pool : AllocationSource::Direct;

            void* result = nullptr;
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                try
                {
                    result = pooled ? allocatePooledLocked(bytes)
                                    : allocateDirectLocked(bytes);
                }
                catch (const Exhausted&)
                {
                    result = allocateDirectLocked(bytes);
                }
            }

            if (policy.onAllocated)
            {
                policy.onAllocated(this, bytes, source);
            }
            return result;
        }
        catch (...)
        {
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                ++m_allocationFailures;
            }
            if (policy.onAllocationFailed)
            {
                policy.onAllocationFailed(this, bytes);
            }
            throw;
        }
    }

    void* MemoryPool::allocatePooledLocked(std::size_t bytes)
    {
        std::size_t needed = 0;
        std::size_t blockSize = 0;

        if (bytes > SizeMax - m_headerOffset)
        {
            throw std::bad_alloc();
        }
        needed = alignUp(m_headerOffset + bytes);

        /// A one-off huge allocation must not become the bucket for every later
        /// small allocation.  Reuse a larger class only when the waste stays
        /// within roughly one size-class step.  Otherwise fall back to the
        /// canonical class for this request.
        /// The extra alignment covers the alignUp() rounding in
        /// nextBlockSize(), so the canonical class is always inside this
        /// window.
        const std::size_t slack = (std::max)(m_options.alignment, needed / 4);
        const std::size_t maxReusable =
            needed > SizeMax - slack - m_options.alignment
                ? SizeMax
                : needed + slack + m_options.alignment;

        auto it = m_freeLists.lower_bound(needed);

        while (it != m_freeLists.end() && it->first <= maxReusable &&
               it->second.head == nullptr)
        {
            ++it;
        }

        if (it == m_freeLists.end() || it->first > maxReusable)
        {
            /// The canonical class is only computed when a new class is needed,
            /// so the steady-state reuse path stays a single map lookup.
            blockSize = nextBlockSize(needed);
            it = m_freeLists.find(blockSize);
            if (it == m_freeLists.end())
                it = m_freeLists.emplace(blockSize, FreeList()).first;
        }
        blockSize = it->first;

        FreeList& list = it->second;
        if (list.head == nullptr)
        {
            addChunkLocked(blockSize);
        }

        void* block = list.head;
        if (block == nullptr)
        {
            /// This should be unreachable because addChunkLocked() must provide
            /// at least one block.
            throw std::bad_alloc();
        }

        void* next = nullptr;
        std::memcpy(&next, block, sizeof(void*));
        list.head = next;
        --list.count;

        BlockHeader* header = reinterpret_cast<BlockHeader*>(
            static_cast<char*>(block) - m_headerOffset);
        header->magic = ActiveMagic;
        header->owner = this;
        header->blockSize = blockSize;
        header->requested = bytes;
        header->source = AllocationSource::Pool;

        m_freeBytes -= blockSize;
        --m_freeBlocks;
        m_inUseBytes += blockSize;
        ++m_inUseBlocks;
        ++m_allocations;
        m_peakInUseBytes = (std::max)(m_peakInUseBytes, m_inUseBytes);
        return block;
    }

    void* MemoryPool::allocateDirectLocked(std::size_t bytes)
    {
        if (bytes > SizeMax - m_headerOffset)
        {
            throw std::bad_alloc();
        }

        const std::size_t blockSize = alignUp(m_headerOffset + bytes);
        void* base = upstreamNew(blockSize);

        BlockHeader* header = static_cast<BlockHeader*>(base);
        header->magic = ActiveMagic;
        header->owner = this;
        header->blockSize = blockSize;
        header->requested = bytes;
        header->source = AllocationSource::Direct;

        m_directInUseBytes += blockSize;
        ++m_directInUseBlocks;
        ++m_directAllocations;
        m_peakDirectInUseBytes =
            (std::max)(m_peakDirectInUseBytes, m_directInUseBytes);

        return static_cast<char*>(base) + m_headerOffset;
    }

    void MemoryPool::addChunkLocked(std::size_t blockSize)
    {
        /// chunkSize is a target, not a hard minimum.  When one block is larger
        /// than the target, minBlocksPerChunk lets callers trade resident
        /// memory for fewer upstream allocations.
        std::size_t blocks = m_options.chunkSize / blockSize;
        if (blocks < m_options.minBlocksPerChunk)
        {
            blocks = m_options.minBlocksPerChunk;
        }

        if (m_options.maxTotalBytes != 0)
        {
            const std::size_t remaining =
                m_upstreamBytes < m_options.maxTotalBytes
                    ? m_options.maxTotalBytes - m_upstreamBytes
                    : 0;
            if (remaining < blockSize)
            {
                if (reuseIdleChunkLocked(blockSize))
                {
                    return;
                }
                throw Exhausted();
            }
            if (blocks > remaining / blockSize)
            {
                blocks = remaining / blockSize;
            }
        }

        if (blocks == 0 || blockSize > SizeMax / blocks)
        {
            throw std::bad_alloc();
        }
        const std::size_t chunkBytes = blockSize * blocks;
        if (m_upstreamBytes > SizeMax - chunkBytes)
        {
            throw std::bad_alloc();
        }

        void* base = upstreamNew(chunkBytes);
        try
        {
            m_chunks.push_back(Chunk{ base, chunkBytes, blockSize, blocks });
        }
        catch (...)
        {
            upstreamDelete(base);
            throw;
        }

        auto it = m_freeLists.find(blockSize);
        assert(it != m_freeLists.end());
        FreeList& list = it->second;

        initializeChunkBlocksLocked(base, blockSize, blocks, list);

        m_upstreamBytes += chunkBytes;
        m_freeBytes += chunkBytes;
        m_freeBlocks += blocks;
    }

    void MemoryPool::initializeChunkBlocksLocked(void* base,
                                                 std::size_t blockSize,
                                                 std::size_t blocks,
                                                 FreeList& list)
    {
        for (std::size_t i = 0; i < blocks; ++i)
        {
            char* blockBase = static_cast<char*>(base) + i * blockSize;
            BlockHeader* header = reinterpret_cast<BlockHeader*>(blockBase);
            header->magic = FreeMagic;
            header->owner = this;
            header->blockSize = blockSize;
            header->requested = 0;
            header->source = AllocationSource::Pool;

            void* user = blockBase + m_headerOffset;
            void* head = list.head;
            std::memcpy(user, &head, sizeof(void*));
            list.head = user;
        }
        list.count += blocks;
    }

    std::size_t
    MemoryPool::countFreeBlocksInChunkLocked(const Chunk& chunk) const
    {
        const auto listIt = m_freeLists.find(chunk.blockSize);
        if (listIt == m_freeLists.end() || listIt->second.count < chunk.blocks)
        {
            return 0;
        }

        const auto begin = reinterpret_cast<std::uintptr_t>(chunk.base);
        const auto end = begin + chunk.bytes;
        std::size_t count = 0;
        for (void* node = listIt->second.head; node != nullptr;)
        {
            void* next = nullptr;
            std::memcpy(&next, node, sizeof(next));

            const auto address = reinterpret_cast<std::uintptr_t>(node);
            if (address >= begin && address < end)
            {
                ++count;
            }
            node = next;
        }
        return count;
    }

    bool MemoryPool::reuseIdleChunkLocked(std::size_t blockSize)
    {
        std::size_t bestBytes = 0;

        auto it = m_chunks.begin();
        auto chunk = m_chunks.end();
        for (; it != m_chunks.end(); ++it)
        {
            const Chunk& candidate = *it;
            if (candidate.blocks == 0 || candidate.bytes < blockSize)
            {
                continue;
            }
            if (countFreeBlocksInChunkLocked(candidate) != candidate.blocks)
            {
                continue;
            }

            /// Best fit preserves larger idle chunks for larger later requests.
            if (chunk == m_chunks.end() || candidate.bytes < bestBytes)
            {
                chunk = it;
                bestBytes = candidate.bytes;
            }
        }

        if (chunk == m_chunks.end())
        {
            return false;
        }

        const std::size_t oldBlockSize = chunk->blockSize;
        const std::size_t oldBlocks = chunk->blocks;
        const std::size_t oldUsableBytes = oldBlockSize * oldBlocks;
        const std::size_t oldWasteBytes = chunk->bytes - oldUsableBytes;

        const auto oldListIt = m_freeLists.find(oldBlockSize);
        assert(oldListIt != m_freeLists.end());
        FreeList& oldList = oldListIt->second;

        const auto begin = reinterpret_cast<std::uintptr_t>(chunk->base);
        const auto end = begin + chunk->bytes;
        void* newHead = nullptr;
        void* tail = nullptr;
        std::size_t newCount = 0;
        std::size_t removedBlocks = 0;
        for (void* node = oldList.head; node != nullptr;)
        {
            void* next = nullptr;
            std::memcpy(&next, node, sizeof(next));

            const auto address = reinterpret_cast<std::uintptr_t>(node);
            if (address >= begin && address < end)
            {
                ++removedBlocks;
            }
            else
            {
                if (tail != nullptr)
                {
                    std::memcpy(tail, &node, sizeof(node));
                }
                else
                {
                    newHead = node;
                }
                tail = node;
                ++newCount;
            }
            node = next;
        }
        if (tail != nullptr)
        {
            void* nullNext = nullptr;
            std::memcpy(tail, &nullNext, sizeof(nullNext));
        }
        oldList.head = newHead;
        oldList.count = newCount;
        assert(removedBlocks == oldBlocks);

        const std::size_t newBlocks = chunk->bytes / blockSize;
        assert(newBlocks != 0);
        const std::size_t newUsableBytes = newBlocks * blockSize;
        const std::size_t newWasteBytes = chunk->bytes - newUsableBytes;

        m_freeBytes -= oldUsableBytes;
        m_freeBlocks -= oldBlocks;
        m_wasteBytes -= oldWasteBytes;

        chunk->blockSize = blockSize;
        chunk->blocks = newBlocks;
        m_wasteBytes += newWasteBytes;

        auto newListIt = m_freeLists.find(blockSize);
        if (newListIt == m_freeLists.end())
        {
            newListIt = m_freeLists.emplace(blockSize, FreeList()).first;
        }
        FreeList& newList = newListIt->second;
        initializeChunkBlocksLocked(chunk->base, blockSize, newBlocks, newList);
        m_freeBytes += newUsableBytes;
        m_freeBlocks += newBlocks;
        return true;
    }

    void MemoryPool::deallocate(void* ptr) noexcept
    {
        if (ptr == nullptr)
        {
            return;
        }

        BlockHeader* header = reinterpret_cast<BlockHeader*>(
            static_cast<char*>(ptr) - m_headerOffset);

        bool pooled = false;
        bool released = false;
        std::size_t requested = 0;

        {
            std::lock_guard<std::mutex> lock(m_mutex);

            if (header->magic != ActiveMagic || header->owner != this)
            {
                ++m_invalidDeallocations;
                return;
            }

            requested = header->requested;
            const std::size_t blockSize = header->blockSize;

            if (header->source == AllocationSource::Direct)
            {
                if (m_directInUseBytes < blockSize || m_directInUseBlocks == 0)
                {
                    ++m_invalidDeallocations;
                    return;
                }

                header->magic = FreeMagic;
                upstreamDelete(header);

                m_directInUseBytes -= blockSize;
                --m_directInUseBlocks;
                ++m_directDeallocations;
                pooled = false;
                released = true;
            }
            else
            {
                auto it = m_freeLists.find(blockSize);
                if (it == m_freeLists.end() || m_inUseBytes < blockSize ||
                    m_inUseBlocks == 0)
                {
                    ++m_invalidDeallocations;
                    return;
                }

                FreeList& list = it->second;
                header->magic = FreeMagic;

                void* head = list.head;
                std::memcpy(ptr, &head, sizeof(void*));
                list.head = ptr;
                ++list.count;

                m_freeBytes += blockSize;
                ++m_freeBlocks;
                m_inUseBytes -= blockSize;
                --m_inUseBlocks;
                ++m_deallocations;
                pooled = true;
                released = true;
            }
        }

        if (released && m_options.policy.onDeallocated)
        {
            m_options.policy.onDeallocated(this, requested,
                                           pooled ? AllocationSource::Pool
                                                  : AllocationSource::Direct);
        }
    }

    void MemoryPool::releaseChunksLocked() noexcept
    {
        for (const Chunk& chunk : m_chunks)
        {
            upstreamDelete(chunk.base);
        }
        m_chunks.clear();
    }

    void MemoryPool::releaseAll()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_inUseBlocks != 0 || m_directInUseBlocks != 0)
        {
            throw std::logic_error(
                "MemoryPool::releaseAll: live blocks still exist");
        }

        releaseChunksLocked();
        m_freeLists.clear();
        m_upstreamBytes = 0;
        m_freeBytes = 0;
        m_wasteBytes = 0;
        m_freeBlocks = 0;
        m_inUseBytes = 0;
        m_inUseBlocks = 0;
        m_directInUseBytes = 0;
        m_directInUseBlocks = 0;

        /// Keep cumulative counters (allocations, deallocations, failures,
        /// peaks) so Stats remains useful as a lifetime diagnostic.
    }

    MemoryPool::Stats MemoryPool::stats() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);

        Stats result;
        result.upstreamBytes = m_upstreamBytes;
        result.inUseBytes = m_inUseBytes;
        result.freeBytes = m_freeBytes;
        result.wasteBytes = m_wasteBytes;
        result.inUseBlocks = m_inUseBlocks;
        result.freeBlocks = m_freeBlocks;
        result.chunks = m_chunks.size();
        result.allocations = m_allocations;
        result.deallocations = m_deallocations;
        result.allocationFailures = m_allocationFailures;
        result.invalidDeallocations = m_invalidDeallocations;
        result.peakInUseBytes = m_peakInUseBytes;
        result.directInUseBytes = m_directInUseBytes;
        result.directInUseBlocks = m_directInUseBlocks;
        result.directAllocations = m_directAllocations;
        result.directDeallocations = m_directDeallocations;
        result.peakDirectInUseBytes = m_peakDirectInUseBytes;
        result.totalInUseBytes = m_inUseBytes + m_directInUseBytes;
        return result;
    }

    const MemoryPool::Options& MemoryPool::options() const noexcept
    {
        return m_options;
    }

    bool MemoryPool::isEmpty() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_inUseBlocks == 0 && m_directInUseBlocks == 0;
    }

    bool MemoryPool::isPooled(const void* ptr) const
    {
        if (ptr == nullptr)
        {
            return false;
        }

        const BlockHeader* header = reinterpret_cast<const BlockHeader*>(
            static_cast<const char*>(ptr) - m_headerOffset);

        std::lock_guard<std::mutex> lock(m_mutex);
        return header->magic == ActiveMagic && header->owner == this &&
               header->source == AllocationSource::Pool;
    }

    bool MemoryPool::isDirect(const void* ptr) const
    {
        if (ptr == nullptr)
        {
            return false;
        }

        const BlockHeader* header = reinterpret_cast<const BlockHeader*>(
            static_cast<const char*>(ptr) - m_headerOffset);

        std::lock_guard<std::mutex> lock(m_mutex);
        return header->magic == ActiveMagic && header->owner == this &&
               header->source == AllocationSource::Direct;
    }

    std::string MemoryPool::toStatsString() const
    {
        const auto& stats = this->stats();
        // clang-format off

    std::ostringstream oss;
    oss<< "upstreamBytes: " << stats.upstreamBytes << ",inUseBytes: " 
        << stats.inUseBytes<<", freeBytes: "<<stats.freeBytes<<"\r\n"
        << "inUseBlocks: "<< stats.inUseBlocks << ", freeBlocks: "
        << stats.freeBlocks<<", chunks: "<<"\r\n"
        << "allocations: "<<stats.allocations<<", deallocations: " 
        << stats.deallocations << ", allocationFailures: " << stats.allocationFailures 
        << ", invalidDeallocations: " << stats.invalidDeallocations << "\r\n"
        << "directInUseBytes: " << stats.directInUseBytes << ", directInUseBlocks: " 
        << stats.directInUseBlocks << ", directAlloctions: " << stats.directAllocations
        << ", directDeallocations: " << stats.directDeallocations << "\r\n"
        <<"totalInUseBytes: " << stats.totalInUseBytes << ", peakInUseBytes: "
        << stats.peakInUseBytes << ", peakDirectInUseBytes: " << stats.peakDirectInUseBytes << "\r\n";
    
    return oss.str();
        // clang-format on
    }
} // namespace gzs::utl