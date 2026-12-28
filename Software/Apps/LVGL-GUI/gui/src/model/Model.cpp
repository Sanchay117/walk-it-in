#include "gui/model/Model.hpp"
#include "gui/model/ModelListener.hpp"
#include "SDK/Kernel/KernelProviderGUI.hpp"
#include "SDK/Messages/MessageGuard.hpp"
#include "SDK/Port/LVGL/LvglPort.hpp"

Model::Model() : kernel(SDK::KernelProviderGUI::GetInstance().getKernel())
{
    SDK::LVGL::Port::GetInstance().setAppLifeCycleCallback(this);
    SDK::LVGL::Port::GetInstance().setCustomMessageHandler(this);
}

void Model::exitApp()
{
    SDK::LVGL::Port::GetInstance().setAppLifeCycleCallback(nullptr);
    SDK::LVGL::Port::GetInstance().setCustomMessageHandler(nullptr);
    kernel.sys.exit();
}

void Model::send(Walk::Task task, int deadline, Walk::Preferences prefs)
{
    SDK::send_msg<Walk::Action>(kernel, task, deadline, prefs);
}

bool Model::customMessageHandler(SDK::MessageBase* msg)
{
    if (screen && msg->getType() == Walk::UpdateId) {
        const auto* m = static_cast<Walk::Update*>(msg);
        screen->update(m->view, m->notice);
    } else if (screen && msg->getType() == Walk::ProgressId) {
        screen->progress(static_cast<Walk::Report*>(msg)->data);
    }
    return true;
}
