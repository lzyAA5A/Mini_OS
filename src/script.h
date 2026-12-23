#pragma once
#include <string>

// 传给可执行进程的参数（调用方在 proc_wait 返回前保持有效）
struct ScriptArg {
  std::string path;  // 已解析的显示路径 A:\...
  std::string args;  // 附加参数（空格分隔）
};
