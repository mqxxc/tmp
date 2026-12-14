#pragma once
#include "pack/ProtocolPack.h"
#include <memory>

namespace gzs
{
    namespace app
    {
        class CommanderManager;

        /**
         * @brief 所有命令处理基类，后续同种命令放在一个子类中处理
         *
         */
        class CommanderBase
        {
        public:
            CommanderBase(CommanderManager* manager);
            virtual ~CommanderBase() = default;

            /**
             * @brief 处理完整帧消息
             *
             * @param msg 待处理的帧消息
             * @return 响应包
             */
            virtual std::vector<uint8_t>
            execute(std::shared_ptr<gzs::dev::ProtocolPack> pack);

            /**
             * @brief 探测当前消息此命令是否有能力处理
             *
             * @param msg 探测用的帧消息
             * @return true 探测成功本命令对象拥有能力处理
             * @return false 探测失败本命令对象没有能力处理
             */
            virtual bool detect(std::shared_ptr<gzs::dev::ProtocolPack> pack) = 0;

        protected:
            /**
             * @brief
             * 根据包内容进行响应的行为(诸如设置和读取DDR)并返回对应的响应包
             *
             * @param pack 由unpack解出来的包
             * @return std::shared_ptr<gzs::dev::ProtocolPack>
             * 返回处理完后的响应包
             */
            virtual std::shared_ptr<gzs::dev::ProtocolPack>
            actions(std::shared_ptr<gzs::dev::ProtocolPack> pack) = 0;

            /**
             * @brief 将响应包转成对应的消息数据
             *
             * @param pack 由behavior返回的响应包
             * @return std::vector<uint8_t> 响应数据
             */
            virtual std::vector<uint8_t>
            packaging(std::shared_ptr<gzs::dev::ProtocolPack> pack);

        protected:
            CommanderManager* m_manager; // 命令管理类指针
        };
    } // namespace app
} // namespace gzs