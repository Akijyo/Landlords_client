# 欢乐斗地主（联机版客户端）Qt6 + C++17

本工程是**Windows** 下的 C++17 / Qt 6.8.2 客户端，实现：

- HTTP 登录/注册（`/api/login`、`/api/register`）获取 token
- WebSocket 联机流程（`/ws?token=...`）：
  - 匹配 / 取消匹配
  - 房间准备
  - 发牌（含发牌动画 + 每张发牌音效）
  - 叫分/抢地主（不抢/1/2/3 分按钮 + 提示/语音）
  - 出牌（出牌/不出按钮 + 点击选牌跳起/复位 + 本地可压校验）
  - 结算面板（计分 + 继续游戏=自动重新匹配）

> UI 结构与资源组织尽量对齐你提供的单机版项目（同名 UI、同名资源路径、同类布局）。

---

## 1. 运行服务端

先在 WSL/Ubuntu 启动你提供的服务端（HTTP + WebSocket）。

- HTTP：用于登录/注册
- WS：用于游戏消息

---

## 2. Windows 编译（CMake + Qt 6.8.2）

### 2.1 准备

- 安装 Qt 6.8.2（勾选组件：**Qt WebSockets**、**Qt Multimedia**）
- 安装 CMake（>= 3.16）
- MSVC 2022（或 MinGW 也可以，但你这边更推荐 MSVC）

### 2.2 CMake 构建

在工程根目录执行（PowerShell）：

```bash
mkdir build
cd build
cmake .. -G "Visual Studio 17 2022" -A x64
cmake --build . --config Release
```

构建产物：

- `build/Release/ddz_client.exe`

---

## 3. 使用说明

1. 启动 `ddz_client.exe`
2. 在登录窗口输入：
   - Host：例如 `127.0.0.1`
   - Port：服务端端口（HTTP/WS 同端口）
   - 用户名/密码：注册或登录
3. 登录成功后进入大厅：
   - 点击「开始匹配」
   - 匹配成功后点击「准备」
4. 发牌与游戏流程由服务端驱动。

---

## 4. 代码结构（你最常改的）

- `GamePannel.*`：主窗口
  - `GamePanelInit.cpp`：UI/资源初始化
  - `GamePanelProcess.cpp`：**联机流程状态机**（按服务端消息驱动）
  - `GamePanelAnim.cpp`：**发牌/地主牌动画**
  - `GamePanelUi.cpp`：选牌/出牌 UI、提示/音效
- `net/DdzClient.*`：WebSocket JSON 协议封装
- `LoginDialog.*`：HTTP 登录/注册

---

## 5. 备注

- 对手手牌：服务端不会下发对手完整手牌（符合对战公平），因此客户端用“背面牌堆数量”表示。
- 若你后续希望在结算时展示三家剩余手牌，需要服务端额外下发或回放（不建议公开过程手牌）。
