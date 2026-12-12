#include "platform/RegisterHand.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>

namespace gzs
{
    namespace app
    {
        static volatile uint8_t* s_APB_BASEADDR = nullptr; // 寄存器映射地址指针

        constexpr uint32_t c_mmapLen = 64 * 1024; // 映射地址开辟长度
        constexpr uint16_t c_registerUnit = 4;    // 对应32位寄存器

        uint8_t* map_phy_mem(uint32_t addr, int len, char* info)
        {
            static int dev_mem_fd = 0;
            if (dev_mem_fd == 0)
            {
                dev_mem_fd = open("/dev/mem", O_RDWR | O_SYNC);
                if (dev_mem_fd <= 0)
                {
                    perror("open err");
                    exit(-1);
                    return NULL;
                }
            }
            uint8_t* map_base =
                static_cast<uint8_t*>(mmap(NULL, len, PROT_READ | PROT_WRITE,
                                           MAP_SHARED, dev_mem_fd, addr)); // ok
            if (map_base == MAP_FAILED)
            {
                printf("map %s\n", info);
                perror("map_phy_mem error!");
                exit(-1);
                return NULL;
            }
            return map_base;
        }

        /////////////////////// RegisterHand ////////////////////////
        std::vector<uint8_t> RegisterHand::readValue(uint32_t address,
                                                     uint16_t len)
        {
            if (c_mmapLen > address + len && len <= c_registerUnit &&
                s_APB_BASEADDR != nullptr)
            {
                std::vector<uint8_t> res(len, 0x00);
                for (int i = 0; i < len; ++i)
                {
                    res[i] = s_APB_BASEADDR[address + i];
                }

                return res;
            }
            return {};
        }

        int RegisterHand::writeValue(uint32_t address,
                                     const std::vector<uint8_t>& value)
        {
            if (c_mmapLen > address + value.size() &&
                value.size() <= c_registerUnit && s_APB_BASEADDR != nullptr)
            {
                uint32_t pos = address / c_registerUnit;
                uint32_t offset = address % c_registerUnit;

                if (offset + value.size() >= c_registerUnit)
                {
                    return -2;
                }

                auto oldValue = readValue(pos * c_registerUnit, c_registerUnit);
                for (int i = 0; i < value.size(); ++i)
                {
                    oldValue[offset + i] = value[i];
                }

                // HACK 一般的按寄存器地址整个读取或者写入
                switch (c_registerUnit)
                {
                case 4:
                { // 32位寄存器
                    uint32_t tmp = 0x00;
                    memcpy(&tmp, oldValue.data(), c_registerUnit);
                    ((uint32_t*)s_APB_BASEADDR)[pos] = tmp;
                }
                break;
                case 2:
                { // 16位寄存器
                    uint16_t tmp = 0x00;
                    memcpy(&tmp, oldValue.data(), c_registerUnit);
                    ((uint16_t*)s_APB_BASEADDR)[pos] = tmp;
                }
                break;
                default:
                    break;
                }

                // 验证写入是否成功
                auto newVlaue = readValue(pos * c_registerUnit, c_registerUnit);
                return oldValue == newVlaue ? 0 : -3;
            }

            return -1;
        }

        void RegisterHand::initMmap()
        {
            // HACK 替换对应真实的地址
            // 长度不能超过总长度(系统会进行向上取整的页对齐)
            s_APB_BASEADDR = (uint8_t*)map_phy_mem(0x43C00000, 64 * 1024,
                                                   (char*)"APB BASEADDR");
        }
    } // namespace app
} // namespace gzs