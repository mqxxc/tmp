#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "frame_channel.h"
#include "gzapp/command.h"
#include "gzapp/config.h"
#include "gzapp/register.h"
#include "gzapp/sensor.h"
#include "gzapp/service.h"

namespace gzapp {

class Application {
public:
    Application();
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    bool init(const std::string& configPath, std::string& err);
    int run(const std::function<bool()>& shouldStop);

private:
    bool setupFpga(std::string& err);
    bool setupSensor(std::string& err);
    bool setupServices(std::string& err);
    bool setupTransport(std::string& err);

    bool handleFrame(const std::vector<std::uint8_t>& request,
                     std::vector<std::uint8_t>& response);

    Config config_;
    bool crcEnabled_ = true;
    bool allowRawRegisters_ = false;

    std::unique_ptr<IRegisterBackend> fpgaBackend_;
    std::unique_ptr<RegisterMap> registers_;
    std::unique_ptr<II2cBus> i2cBus_;
    std::unique_ptr<SensorController> sensor_;
    std::unique_ptr<ParameterService> parameters_;
    std::unique_ptr<BehaviorService> behaviors_;
    std::unique_ptr<IRawRegisterAccess> rawAccess_;
    std::unique_ptr<CommandDispatcher> dispatcher_;
    std::unique_ptr<FrameChannel> channel_;
};

}  // namespace gzapp
