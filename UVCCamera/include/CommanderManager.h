#pragma once
#include <memory>
#include <vector>

namespace gzs
{
    namespace dev
    {
        class ProtocolPack;
    }
    namespace sys 
    {
        class MmapRegisterBackend;
    }

    namespace app
    {
        class CommanderBase;


        /**
         * @brief
         * Commander管理类，由此注册所有命令类并给出能够处理当前帧包的命令类对象
         *
         */
        class CommanderManager
        {
        public:
            CommanderManager();
            ~CommanderManager() = default;

            void setRegHand(std::shared_ptr<sys::MmapRegisterBackend> regHand);

            /**
             * @brief 探测帧数据返回对应的命令指针
             *
             * @param pack 一个完整的请求包
             * @return std::shared_ptr<CommanderBase>
             * 返回第一个探测成功的命令指针，否者返回空
             */
            std::shared_ptr<CommanderBase>
            dispatch(std::shared_ptr<dev::ProtocolPack> pack);

            /**
             * @brief 获取DDR操作对象
             *
             * @return std::shared_ptr<DDRCommunication> DDR操作对象
             */
            inline std::shared_ptr<sys::MmapRegisterBackend> regHandle() const
            {
                return m_regHand;
            }

        protected:
            /**
             * @brief 初始化注册所有命令
             *
             */
            void initRegisterAll();

        protected:
            /**
             * @brief DDR操作封装类
             *
             */
            std::shared_ptr<sys::MmapRegisterBackend> m_regHand = nullptr;

            /**
             * @brief 已注册的命令列表
             *
             */
            std::vector<std::shared_ptr<CommanderBase>> m_commanders;
        };
    } // namespace app
} // namespace gzs