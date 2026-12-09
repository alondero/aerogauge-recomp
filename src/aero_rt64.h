#ifndef AERO_RT64_H
#define AERO_RT64_H


#include <memory>

#include "ultramodern/renderer_context.hpp"

namespace aero_rt64 {

bool enabled();

std::unique_ptr<ultramodern::renderer::RendererContext>
create_render_context(uint8_t* rdram, ultramodern::renderer::WindowHandle window_handle,
                      bool developer_mode);

}

#endif
