#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include <map>
#include <string>
#include <functional>
#include <mutex>

namespace gzs::utl
{
    /**
    * @class MemoryPool
    * @brief Thread-safe, policy-aware pool of aligned byte blocks.
    *
    * The pool has two allocation paths:
    *
    * - Pooled blocks are rounded up to one of a set of size classes (about 25%
    *   growth) and served from per-class free lists.  A class obtains memory from
    *   the upstream allocator in chunks of at least Options::chunkSize bytes,
    *   unless Options::maxTotalBytes limits the chunk size.
    *   A larger existing class is reused only when the waste is bounded by
    *   roughly one size-class step; otherwise the request gets its own canonical
    *   class.  This prevents a one-off huge allocation from becoming the bucket
    *   for every later small allocation.
    *   When Options::maxTotalBytes prevents a new chunk, a completely idle chunk
    *   may be reformatted for the requested size class without calling upstream.
    * - Direct blocks are allocated individually from the upstream allocator and
    *   are not kept in free lists.  They bypass the pool's chunk accounting.
    *
    * Options::policy decides which path is used and may block before allocation.
    * The policy is executed by MemoryPool itself, so non-OpenCV users get the
    * same behavior as MatPoolAllocator.
    */
    class MemoryPool
    {
    public:
        /**
        * @brief Source of an allocated or released block.
        */
        enum class AllocationSource {
            Pool,  ///< Block came from the pool's size-class free lists.
            Direct ///< Block came directly from the upstream allocator.
        };

        /**
        * @brief Optional callbacks executed by MemoryPool.
        *
        * Every callback is optional.  Empty callbacks mean:
        *
        * - usePool: always use the pool;
        * - waitForCapacity: never wait;
        * - onAllocated/onAllocationFailed/onDeallocated: no-op.
        *
        * The callbacks are called outside the MemoryPool mutex.  They must be
        * safe to call from multiple threads and the post-allocation callbacks must
        * not throw.
        */
        struct Policy
        {
            /// Returns @c true when the request should use a pooled block.
            std::function<bool(const MemoryPool* pool, std::size_t)> usePool;

            /**
            * @brief Blocks until an allocation is allowed.
            * @param bytes Requested payload size.
            * @return @c true to continue, @c false to cancel the allocation.
            */
            std::function<bool(const MemoryPool *pool, std::size_t)> waitForCapacity;

            /**
            * @brief Called after a successful allocation.
            * @param bytes Requested payload size.
            * @param source Pool or Direct.
            */
            std::function<void(const MemoryPool *pool, std::size_t, AllocationSource)>
                onAllocated;

            /**
            * @brief Called after an allocation failed.
            * @param bytes Requested payload size.
            */
            std::function<void(const MemoryPool *pool, std::size_t)> onAllocationFailed;

            /**
            * @brief Called after a block was released.
            * @param bytes Requested payload size.
            * @param source Pool or Direct.
            */
            std::function<void(const MemoryPool *pool, std::size_t, AllocationSource)>
                onDeallocated;
        };

        /**
        * @brief Memory pool configuration.
        */
        struct Options
        {
            /**
            * @brief Target amount of upstream memory requested at a time.
            *
            * The actual chunk is rounded down to a whole number of size-class
            * blocks, except that every chunk contains at least
            * Options::minBlocksPerChunk blocks.  When a block is larger than this
            * value, one block is still a valid chunk.
            */
            std::size_t chunkSize = 1024u * 1024u;

            /**
            * @brief Minimum number of size-class blocks obtained per chunk.
            *
            * The default of 1 avoids retaining unused memory for large blocks.
            * Set this to 2 or more when several large blocks of the same class
            * are expected to be live at the same time.  The effective count can
            * still be reduced by Options::maxTotalBytes.
            */
            std::size_t minBlocksPerChunk = 1;

            /**
            * @brief Alignment of returned pointers.
            *
            * The value must be a power of two and at least alignof(max_align_t).
            * cv::Mat's default allocator uses 64 bytes.
            */
            std::size_t alignment = 64;

            /**
            * @brief Hard limit for pooled upstream bytes.
            *
            * A value of 0 means unlimited.  When the limit would be exceeded,
            * the pool first tries to repurpose a completely idle chunk.  If no
            * idle chunk is large enough, allocate() throws Exhausted.  Direct
            * blocks are not counted against this limit.
            */
            std::size_t maxTotalBytes = 0;

            /// Allocation policy executed by MemoryPool::allocate().
            Policy policy;
        };

        /**
        * @brief Runtime statistics of a MemoryPool.
        *
        * Pooled and direct allocations are reported separately.  The existing
        * pooled fields keep their original meaning; direct fields are additive.
        */
        struct Stats
        {
            /// Total pool bytes obtained from the upstream allocator.
            std::size_t upstreamBytes = 0;

            /// Pooled block bytes currently handed out.
            std::size_t inUseBytes = 0;

            /// Pooled block bytes currently kept in free lists.
            std::size_t freeBytes = 0;

            /// Bytes left unusable when an idle chunk cannot be divided evenly
            /// into the new size class.
            std::size_t wasteBytes = 0;

            /// Number of pooled blocks currently handed out.
            std::size_t inUseBlocks = 0;

            /// Number of pooled blocks currently kept in free lists.
            std::size_t freeBlocks = 0;

            /// Number of pool chunks.
            std::size_t chunks = 0;

            /// Number of successful pooled allocate() calls.
            std::size_t allocations = 0;

            /// Number of pooled deallocate() calls.
            std::size_t deallocations = 0;

            /// Number of failed allocate() calls, pooled or direct.
            std::size_t allocationFailures = 0;

            /// Number of invalid or double deallocate() calls.
            std::size_t invalidDeallocations = 0;

            /// Highest value of inUseBytes observed for pooled blocks.
            std::size_t peakInUseBytes = 0;

            /// Direct block bytes currently handed out.
            std::size_t directInUseBytes = 0;

            /// Number of direct blocks currently handed out.
            std::size_t directInUseBlocks = 0;

            /// Number of successful direct allocate() calls.
            std::size_t directAllocations = 0;

            /// Number of direct deallocate() calls.
            std::size_t directDeallocations = 0;

            /// Highest value of directInUseBytes observed.
            std::size_t peakDirectInUseBytes = 0;

            /// Current total bytes, pooled plus direct.
            std::size_t totalInUseBytes = 0;
        };

        /**
        * @brief Exception thrown when Options::maxTotalBytes is exceeded.
        */
        class Exhausted : public std::bad_alloc
        {
        public:
            /**
            * @brief Returns the exception description.
            * @return Static description string.
            */
            const char *what() const noexcept override { return "MemoryPool capacity exhausted"; }
        };

        /**
        * @brief Exception thrown when the policy cancels an allocation.
        */
        class Cancelled : public std::bad_alloc
        {
        public:
            /**
            * @brief Returns the exception description.
            * @return Static description string.
            */
            const char *what() const noexcept override
            {
                return "MemoryPool allocation cancelled by policy";
            }
        };

        /**
        * @brief Constructs a memory pool.
        * @param options Pool configuration.
        * @throws std::invalid_argument If alignment, chunkSize, or
        *         minBlocksPerChunk is invalid.
        * @throws std::bad_alloc If the internal block layout overflows.
        */
        explicit MemoryPool(const Options &options);

        /**
        * @brief Destroys the pool and releases all pooled chunks.
        * @warning Every block must have been returned before destruction.
        */
        ~MemoryPool();

        MemoryPool(const MemoryPool &) = delete;
        MemoryPool &operator=(const MemoryPool &) = delete;
        MemoryPool(MemoryPool &&) = delete;
        MemoryPool &operator=(MemoryPool &&) = delete;

        /**
        * @brief Allocates an aligned block according to Options::policy.
        * @param bytes Requested payload size.  Zero is treated as one byte.
        * @return Pointer to the aligned payload.
        * @throws Cancelled If waitForCapacity() cancels the request.
        * @throws Exhausted If the pooled capacity would be exceeded.
        * @throws std::bad_alloc If the upstream allocation fails.
        */
        void *allocate(std::size_t bytes);

        /**
        * @brief Returns a block previously obtained from allocate().
        * @param ptr Block pointer.  Passing nullptr is a no-op.
        *
        * The pointer must originate from this pool.  The block source recorded in
        * its header selects pooled or direct release.
        */
        void deallocate(void *ptr) noexcept;

        /**
        * @brief Releases every pooled upstream chunk.
        *
        * No pooled or direct block may remain.  Direct blocks are released
        * individually by deallocate() and are not part of pooled chunks.
        *
        * @throws std::logic_error If any live block remains.
        */
        void releaseAll();

        /**
        * @brief Returns a snapshot of the pool statistics.
        * @return Statistics captured under the pool mutex.
        */
        Stats stats() const;

        /**
        * @brief Returns the immutable pool configuration.
        * @return Reference to the configuration used at construction.
        */
        const Options &options() const noexcept;

        /**
        * @brief Checks whether no block is currently handed out.
        * @return @c true if no pooled or direct block is live.
        */
        bool isEmpty() const;

        /**
        * @brief Checks whether a pointer refers to a pooled block.
        * @param ptr Pointer previously returned by allocate().
        * @return @c true for a pooled block.
        */
        bool isPooled(const void *ptr) const;

        /**
        * @brief Checks whether a pointer refers to a direct block.
        * @param ptr Pointer previously returned by allocate().
        * @return @c true for a direct block.
        */
        bool isDirect(const void *ptr) const;

        /**
        * @brief Convert the current state to a string
        * @return current state string
        */
        std::string toStatsString() const;

    private:
        /**
        * @brief Per-block header stored immediately before the payload.
        */
        struct BlockHeader
        {
            std::uint64_t magic;
            MemoryPool *owner;
            std::size_t blockSize;
            std::size_t requested;
            AllocationSource source;
        };

        /**
        * @brief Singly linked free-list head and block count.
        */
        struct FreeList
        {
            void *head = nullptr;
            std::size_t count = 0;
        };

        /**
        * @brief One pooled upstream chunk.
        */
        struct Chunk
        {
            void *base = nullptr;
            std::size_t bytes = 0;
            std::size_t blockSize = 0;
            std::size_t blocks = 0;
        };

        static constexpr std::uint64_t ActiveMagic = 0x4D4154504F4F4C31ull;
        static constexpr std::uint64_t FreeMagic = 0x4D4154504F4F4C32ull;

        /**
        * @brief Allocates a pooled block while the mutex is held.
        * @param bytes Requested payload size.
        * @return Aligned payload pointer.
        */
        void *allocatePooledLocked(std::size_t bytes);

        /**
        * @brief Allocates a direct block while the mutex is held.
        * @param bytes Requested payload size.
        * @return Aligned payload pointer.
        */
        void *allocateDirectLocked(std::size_t bytes);

        /**
        * @brief Adds one upstream chunk for a size class.
        * @param blockSize Size class block size.
        */
        void addChunkLocked(std::size_t blockSize);

        /**
        * @brief Initializes and links the blocks of a pooled chunk.
        * @param base Chunk base address.
        * @param blockSize Size-class block size.
        * @param blocks Number of blocks to initialize.
        * @param list Free list that receives the initialized blocks.
        */
        void initializeChunkBlocksLocked(void *base, std::size_t blockSize,
                                        std::size_t blocks, FreeList &list);

        /**
        * @brief Repurposes a completely idle chunk for another size class.
        *
        * This path does not call the upstream allocator.  It is used only when
        * adding a new chunk would exceed Options::maxTotalBytes.
        *
        * @param blockSize New size-class block size.
        * @return @c true if an idle chunk was repurposed.
        */
        bool reuseIdleChunkLocked(std::size_t blockSize);

        /**
        * @brief Counts free blocks of a chunk in its current size-class list.
        * @param chunk Chunk to inspect.
        * @return Number of free-list nodes that belong to @p chunk.
        */
        std::size_t countFreeBlocksInChunkLocked(const Chunk &chunk) const;

        /**
        * @brief Frees all pooled chunks without taking the mutex.
        */
        void releaseChunksLocked() noexcept;

        /**
        * @brief Returns the next size class for a needed block size.
        * @param needed Minimum required block size.
        * @return Size class block size.
        */
        std::size_t nextBlockSize(std::size_t needed) const;

        /**
        * @brief Rounds a value up to the configured alignment.
        * @param value Value to round.
        * @return Aligned value.
        * @throws std::bad_alloc On arithmetic overflow.
        */
        std::size_t alignUp(std::size_t value) const;

        /**
        * @brief Allocates upstream memory with the configured alignment.
        * @param bytes Number of bytes to allocate.
        * @return Aligned upstream pointer.
        */
        void *upstreamNew(std::size_t bytes) const;

        /**
        * @brief Releases upstream memory.
        * @param ptr Pointer returned by upstreamNew().
        */
        void upstreamDelete(void *ptr) const noexcept;

        Options m_options;
        std::size_t m_headerOffset = 0;
        std::size_t m_minBlockSize = 0;

        mutable std::mutex m_mutex;
        std::map<std::size_t, FreeList> m_freeLists;
        std::vector<Chunk> m_chunks;

        std::size_t m_upstreamBytes = 0;
        std::size_t m_inUseBytes = 0;
        std::size_t m_freeBytes = 0;
        std::size_t m_wasteBytes = 0;
        std::size_t m_inUseBlocks = 0;
        std::size_t m_freeBlocks = 0;
        std::size_t m_allocations = 0;
        std::size_t m_deallocations = 0;
        std::size_t m_allocationFailures = 0;
        std::size_t m_invalidDeallocations = 0;
        std::size_t m_peakInUseBytes = 0;

        std::size_t m_directInUseBytes = 0;
        std::size_t m_directInUseBlocks = 0;
        std::size_t m_directAllocations = 0;
        std::size_t m_directDeallocations = 0;
        std::size_t m_peakDirectInUseBytes = 0;
    };
} // namespace gzs::utl
