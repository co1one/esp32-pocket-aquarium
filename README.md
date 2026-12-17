# Pocket Aquarium — 开发原型

尚未达到可用产品状态：当前只实现共享C++场景和离屏渲染，LCD传输、横屏、触摸和所有养成/外设功能尚未完成。固件不显示鱼缸，不要烧录。

`./build.sh` 使用上级目录已锁定的CLI、Core和FQBN编译；`./preview.sh` 生成来自同一渲染内核的 preview/prototype.png。桌面测试：
```
c++ -std=c++17 -Wall -Wextra -fsanitize=address,undefined src/scene.cpp tests/scene_test.cpp -o build/scene_test
env -u LD_PRELOAD ./build/scene_test
```
本机全局 LD_PRELOAD 会阻止ASan初始化，因此测试时临时移除，未修改全局配置。

更新：已添加横屏ST7789帧传输并编译通过，但未经硬件验证，屏幕方向、颜色、帧率均未知。画面仍是粗糙原型，不是完整鱼缸；备份及明确烧录授权仍是上板前提。
