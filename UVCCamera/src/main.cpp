#include <signal.h>
#include <cstdio>
#include <cstring>
#include <string>

#include "application.h"

namespace
{
    volatile sig_atomic_t g_stopRequested = 0;

    void handleSignal(int) { g_stopRequested = 1; }

    void installSignalHandlers()
    {
        struct sigaction action{};
        action.sa_handler = handleSignal;
        sigemptyset(&action.sa_mask);
        action.sa_flags = 0;
        ::sigaction(SIGINT, &action, nullptr);
        ::sigaction(SIGTERM, &action, nullptr);

        struct sigaction ignore{};
        ignore.sa_handler = SIG_IGN;
        sigemptyset(&ignore.sa_mask);
        ::sigaction(SIGPIPE, &ignore, nullptr);
    }

} // namespace

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    const std::string appConfigPath = "config/app.ini";
    const std::string regDirPath = "config/reg";

    installSignalHandlers();

    gzs::app::Application application;

    if(!application.initApp(appConfigPath))
    {
        return -1;
    }
    application.initRegister(regDirPath);
    
    return application.run([] { return g_stopRequested != 0; });
}
