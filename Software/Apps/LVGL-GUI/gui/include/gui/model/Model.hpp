#pragma once
#include "SDK/Interfaces/ICustomMessageHandler.hpp"
#include "SDK/Interfaces/IGuiLifeCycleCallback.hpp"
#include "SDK/Kernel/Kernel.hpp"
#include "Commands.hpp"

struct ModelListener;

class Model : public SDK::Interface::IGuiLifeCycleCallback,
              public SDK::Interface::ICustomMessageHandler {
public:
    Model();
    void bind(ModelListener* listener) { screen = listener; }
    void send(Walk::Task task, int deadline = 0, Walk::Preferences prefs = {});
    void exitApp();

private:
    ModelListener* screen = nullptr;
    const SDK::Kernel& kernel;
    void onStart() override {}
    void onResume() override { send(Walk::Task::Sync); }
    void onSuspend() override {}
    void onStop() override {}
    bool customMessageHandler(SDK::MessageBase* msg) override;
};
