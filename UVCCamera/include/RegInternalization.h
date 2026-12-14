#pragma once
#include <memory>
#include <string>

namespace gzs
{
    namespace sys
    {
        class MmapRegisterBackend;
    }
    
    namespace app
    {
        class RegInternalization
        {
        public:
            struct RegLayoutInfo
            {
                uint32_t sensorAOffset = 0;
                uint32_t sensorBOffset = 0;
                uint32_t sensorSPIAOffset = 0;
                uint32_t sensorSPIBOffset = 0;
                uint32_t sensorLen = 0;
                uint32_t sensorSPILen = 0;
                uint8_t regWidth = 0;
            };
            RegInternalization(std::shared_ptr<sys::MmapRegisterBackend> mmap);
            ~RegInternalization() = default;

            void setRegParagraph(const RegLayoutInfo& info);


        public:
            bool toFile(const std::string& dirPath);
            bool initRegFromFile(const std::string& dirPath);

        private:
            std::shared_ptr<sys::MmapRegisterBackend> m_mmap = nullptr;
            RegLayoutInfo m_regInfo;
        };
    } // namespace app

} // namespace gzs