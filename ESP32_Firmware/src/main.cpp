#include "AppAudio.hpp"
#include "AppDriver.hpp"
#include "AppMem.hpp"
#include "AppRmaker.hpp"

namespace
{
    app::AppAudio audio;
    app::AppDriver driver;
    app::AppMem mem;
    app::AppRmaker rainmaker;
}

extern "C" void app_main(void)
{
    driver.init();
    rainmaker.init();
    rainmaker.start();

    // Wait for provisioning and network connection.
    driver.start();

    mem.print();

    if (!audio.init([](bool state) {
        rainmaker.update(state);
    }) || !audio.start())
    {
        ESP_LOGE("main", "Audio initialization failed.");
    }

    mem.print();
    mem.monitor();
}