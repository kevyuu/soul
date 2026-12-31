#include "soul.slangh"
#include "render_nodes/rt_reflection/rt_reflection.shared.hlsl"

[[vk::push_constant]] InitDispatchArgsPC push_constant;

[numthreads(1, 1, 1)] 
void cs_main() {
  let dispatch_arg : DispatchArg = {0, 1, 1};
  *push_constant.filter_dispatch_arg_buffer = dispatch_arg;
  *push_constant.copy_dispatch_arg_buffer = dispatch_arg;
}
