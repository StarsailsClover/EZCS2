#pragma once

// EZCS2 Lua Sandbox (Phase 4 - 合法化功能扩展)
//
// 设计依据：en1gma Lua API 调研（PLAN.md Phase 4 章节）
//   - 脚本即文件：.lua 丢进 scripts/lua/ 即生效，无需重启
//   - 事件回调而非轮询：C++ 侧做 GSI state-diff，向脚本推送事件
//   - 沙盒文件 I/O：限定到 scripts/lua/ 子目录，禁止绝对路径
//   - 不暴露任何内存 / schema / 接口指针
//
// 白名单 API（参考 en1gma 绿列）：
//   log(msg)                          - 写日志
//   utils.random(min, max)            - 随机数
//   utils.clamp(v, min, max)          - 钳制
//   utils.lerp(a, b, t)               - 线性插值
//   filesystem.read(name)             - 读 scripts/lua/ 下文件
//   filesystem.write(name, content)   - 写
//   filesystem.append(name, content)  - 追加
//   filesystem.exists(name)           - 判断
//   client.log(msg)                   - 同 log
//   client.add_event_callback(evt, fn)- 注册事件回调
//   database.save(key, value)         - KV 存储（持久化到 scripts/lua/_state.json）
//   database.load(key)                - 读取
//
// 支持的事件类型（由 C++ GSI state-diff 触发）：
//   "map_load"        - 地图加载
//   "round_start"     - 回合开始
//   "round_end"       - 回合结束（含 winner）
//   "player_hurt"     - 玩家受伤（基于 round_damage diff）
//   "player_death"    - 玩家击杀（基于 round_kills diff）
//
// 合规硬约束：
//   - 沙盒启动时移除 io / os / package / debug 中不安全函数
//   - filesystem 强制限定到 scripts/lua/ 子目录
//   - 脚本不能 require 外部 C 模块

#include <string>
#include <vector>
#include <functional>
#include <mutex>
#include <atomic>

// Forward declare lua_State（避免在头文件暴露 lua.hpp）
struct lua_State;

namespace ezcs2 {

struct CompetitiveSnapshot;

class LuaSandbox {
public:
    LuaSandbox();
    ~LuaSandbox();

    // 初始化沙盒：创建 lua_State，注册白名单 API
    // scriptsDir 为脚本目录绝对路径（一般 <exe>/scripts/lua/）
    bool initialize(const std::string& scriptsDir);

    // 关闭沙盒
    void shutdown();

    // 扫描 scriptsDir 加载所有 .lua 文件
    // 返回加载的脚本数量；失败返回 -1
    int loadAllScripts();

    // 重新加载（先清理回调，再 loadAllScripts）
    int reload();

    // 触发事件：把 snapshot 转成 Lua table 传给回调
    // eventType: "map_load" / "round_start" / "round_end" / "player_hurt" / "player_death"
    // payload: 事件附加数据 JSON（如 round_end 的 winner）
    void triggerEvent(const std::string& eventType, const std::string& payloadJson);

    // 状态 JSON（/api/scripts/status）
    std::string statusJson() const;

    // 列出已加载脚本
    std::vector<std::string> listLoadedScripts() const;

    // 是否已初始化
    bool isInitialized() const { return initialized_.load(); }

private:
    lua_State* L_ = nullptr;
    std::string scriptsDir_;
    std::atomic<bool> initialized_{false};
    mutable std::mutex mutex_;

    std::vector<std::string> loadedScripts_;
    int loadedCount_ = 0;
    int failedCount_ = 0;

    // 注册白名单 API
    void registerSandboxGlobals();
    // 移除不安全库（io/os/package/debug 的部分函数）
    void quarantineUnsafeGlobals();
    // 把 CompetitiveSnapshot 转成 Lua table 压栈
    void pushSnapshotTable(const CompetitiveSnapshot& snap);
    // 把 payload JSON 解析为 Lua table 压栈
    void pushJsonAsTable(const std::string& jsonStr);

    // 持久化 KV store 路径
    std::string kvStorePath_;
    void loadKvStore();
    void saveKvStore();
};

} // namespace ezcs2
