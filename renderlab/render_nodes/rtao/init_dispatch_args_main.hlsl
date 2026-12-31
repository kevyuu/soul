#include "soul.slangh"
#include "render_nodes/rtao/rtao.shared.hlsl"

[[vk::push_constant]] InitDispatchArgsPC push_constant;

[numthreads(1, 1, 1)] 
void cs_main() {
  *push_constant.filter_dispatch_arg_buffer = {0, 1, 1};
}
