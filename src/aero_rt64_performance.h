#ifndef AERO_RT64_PERFORMANCE_H
#define AERO_RT64_PERFORMANCE_H

#include <cstdint>

namespace RT64 {
struct Application;
}

namespace aero::rt64_performance {

enum class Scene { Racing, Paused, Other };

void attach(RT64::Application* application);
void detach();
void refresh(RT64::Application* application, Scene scene, uint32_t framebuffer);

}

#endif
