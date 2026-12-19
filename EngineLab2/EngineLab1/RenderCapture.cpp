#include "RenderCapture.h"
#include "../external/renderdoc/renderdoc_app.h"
#include <cstdlib>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#else
#include <dlfcn.h>
#endif
namespace RenderCapture {
void NextFrame() {
    if(!std::getenv("ENGINE_RENDERDOC_CAPTURE"))return;
#ifdef _WIN32
    auto module=GetModuleHandleA("renderdoc.dll");
    auto get=module?reinterpret_cast<pRENDERDOC_GetAPI>(GetProcAddress(module,"RENDERDOC_GetAPI")):nullptr;
#else
    auto get=reinterpret_cast<pRENDERDOC_GetAPI>(dlsym(RTLD_DEFAULT,"RENDERDOC_GetAPI"));
#endif
    RENDERDOC_API_1_4_0* api=nullptr;
    if(get && get(eRENDERDOC_API_Version_1_4_0,reinterpret_cast<void**>(&api)))api->TriggerCapture();
}
}
