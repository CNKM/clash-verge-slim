# 第三方源码（C01 引入，静态编入 exe）

| 目录 | 来源 | 版本 | 许可 |
| --- | --- | --- | --- |
| `yaml-cpp\` | https://github.com/jbeder/yaml-cpp/releases/tag/0.8.0（zip 源码：include/ + src/ + LICENSE） | 0.8.0 | MIT（见 `yaml-cpp\LICENSE`） |
| `nlohmann\json.hpp` | https://github.com/nlohmann/json/releases/latest/download/json.hpp | 单头最新 release（约 953 KB） | MIT（见 `nlohmann\LICENSE.MIT`，取自 json 仓库） |

## 构建注意
- `yaml-cpp` 直接以源码形式由 `build.cmd` 通配编译（`src\third_party\yaml-cpp\src\*.cpp`），静态链入 exe，不需要单独构建库。
- 本 vendored 副本在 `yaml-cpp\include\yaml-cpp\dll.h` 顶部默认定义 `YAML_CPP_STATIC_DEFINE`（原版需 CMake 或手工传入；否则 MSVC 会按 dllimport 报错）。如改用编译参数，也可额外加 `/DYAML_CPP_STATIC_DEFINE`，不冲突。
- `nlohmann/json.hpp` 为单头，直接 `#include "nlohmann/json.hpp"`（编译时加 `/I src\third_party` 或相对路径）。
- 两者均为 MIT，保留 LICENSE 文件即可；本项目整体仍为 GPL-3.0。
