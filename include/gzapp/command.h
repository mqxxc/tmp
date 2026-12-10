#pragma once

#include <cstdint>
#include <string>

#include "gzapp/protocol.h"
#include "gzapp/register.h"
#include "gzapp/service.h"

namespace gzapp {

// Turns protocol requests into parameter/behavior/register operations and
// fills the response frame (same sequence number and command code).
class CommandDispatcher {
public:
    CommandDispatcher(ParameterService& parameters, BehaviorService& behaviors,
                      IRawRegisterAccess* rawRegisters = nullptr, bool allowRawRegisters = false);

    void setAllowRawRegisters(bool allow) { allowRawRegisters_ = allow; }

    // Returns false only when the frame should not be answered (it is not a
    // request).  Protocol level failures are reported in response.status.
    bool dispatch(const protocol::Frame& request, protocol::Frame& response, std::string& err);

private:
    protocol::Status handleGet(const protocol::Frame& request, protocol::Frame& response,
                               std::string& err);
    protocol::Status handleSet(const protocol::Frame& request, protocol::Frame& response,
                               std::string& err);
    protocol::Status handleBehavior(const protocol::Frame& request, protocol::Frame& response,
                                    std::string& err);
    protocol::Status handleReadRegister(const protocol::Frame& request, protocol::Frame& response,
                                        std::string& err);
    protocol::Status handleWriteRegister(const protocol::Frame& request, protocol::Frame& response,
                                         std::string& err);

    ParameterService& parameters_;
    BehaviorService& behaviors_;
    IRawRegisterAccess* rawRegisters_;
    bool allowRawRegisters_;
};

}  // namespace gzapp
