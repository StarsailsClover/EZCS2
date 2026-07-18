// EZCS2 Lua Sandbox Implementation
// 嵌入 Lua 5.4，提供白名单 API 给 scripts/lua/*.lua 脚本

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "LuaSandbox.hpp"
#include "../gsi/GSIServer.hpp"
#include "../common/Logger.hpp"
#include <Windows.h>

#include <nlohmann/json.hpp>

#include <chrono>
#include <ctime>
#include <random>
#include <sstream>
#include <fstream>
#include <algorithm>
#include <map>
#include <filesystem>
#include <functional>

// Lua 头文件用 C 链接
extern "C" {
#include <lua.h>
#include <lualib.h>
#include <lauxlib.h>
}

namespace ezcs2 {

using json = nlohmann::json;
namespace fs = std::filesystem;

// 从 registry 取 LuaSandbox* 指针
static LuaSandbox* getSandbox(lua_State* L) {
    lua_getfield(L, LUA_REGISTRYINDEX, "_EZCS2_SANDBOX_PTR");
    void* p = lua_touserdata(L, -1);
    lua_pop(L, 1);
    return static_cast<LuaSandbox*>(p);
}

// 取 scriptsDir_（也存到 registry）
static std::string getSandboxDir(lua_State* L) {
    lua_getfield(L, LUA_REGISTRYINDEX, "_EZCS2_SANDBOX_DIR");
    const char* s = lua_tostring(L, -1);
    std::string dir = s ? s : "";
    lua_pop(L, 1);
    return dir;
}

// ============ log(msg) ============
static int l_log(lua_State* L) {
    const char* msg = luaL_checkstring(L, 1);
    LOG_INFO(std::string("[Lua] ") + (msg ? msg : ""));
    return 0;
}

// ============ utils.random(min, max) ============
static int l_utils_random(lua_State* L) {
    lua_Integer lo = luaL_checkinteger(L, 1);
    lua_Integer hi = luaL_checkinteger(L, 2);
    if (hi < lo) std::swap(lo, hi);
    static std::mt19937_64 rng{std::random_device{}()};
    std::uniform_int_distribution<lua_Integer> dist(lo, hi);
    lua_pushinteger(L, dist(rng));
    return 1;
}

// ============ utils.clamp(v, min, max) ============
static int l_utils_clamp(lua_State* L) {
    lua_Number v = luaL_checknumber(L, 1);
    lua_Number lo = luaL_checknumber(L, 2);
    lua_Number hi = luaL_checknumber(L, 3);
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    lua_pushnumber(L, v);
    return 1;
}

// ============ utils.lerp(a, b, t) ============
static int l_utils_lerp(lua_State* L) {
    lua_Number a = luaL_checknumber(L, 1);
    lua_Number b = luaL_checknumber(L, 2);
    lua_Number t = luaL_checknumber(L, 3);
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    lua_pushnumber(L, a + (b - a) * t);
    return 1;
}

// 路径安全化：把 name 拼到 dir 下，规范化后检查是否在 dir 内
// 返回空 string 表示越权
static std::string safePath(const std::string& dir, const std::string& name) {
    if (name.empty()) return "";
    // 禁止盘符 / ".." 跳层
    if (name.find(':') != std::string::npos) return "";
    if (name.find("..") != std::string::npos) return "";
    fs::path base(dir);
    fs::path full = base / name;
    std::error_code ec;
    fs::path canon = fs::weakly_canonical(full, ec);
    if (ec) return "";
    std::string baseStr = fs::weakly_canonical(base, ec).string();
    std::string canonStr = canon.string();
    if (canonStr.rfind(baseStr, 0) != 0) return "";
    return canonStr;
}

// ============ filesystem.read(name) ============
static int l_fs_read(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    std::string dir = getSandboxDir(L);
    std::string full = safePath(dir, name);
    if (full.empty()) {
        luaL_error(L, "filesystem.read: invalid path '%s'", name);
        return 0;
    }
    std::ifstream f(full, std::ios::binary);
    if (!f.is_open()) {
        lua_pushnil(L);
        lua_pushstring(L, "file_not_found");
        return 2;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    std::string content = ss.str();
    lua_pushlstring(L, content.data(), content.size());
    return 1;
}

// ============ filesystem.write(name, content) ============
static int l_fs_write(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    size_t len = 0;
    const char* data = luaL_checklstring(L, 2, &len);
    std::string dir = getSandboxDir(L);
    std::string full = safePath(dir, name);
    if (full.empty()) {
        luaL_error(L, "filesystem.write: invalid path '%s'", name);
        return 0;
    }
    std::ofstream f(full, std::ios::binary | std::ios::trunc);
    if (!f.is_open()) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "open_failed");
        return 2;
    }
    f.write(data, static_cast<std::streamsize>(len));
    lua_pushboolean(L, 1);
    return 1;
}

// ============ filesystem.append(name, content) ============
static int l_fs_append(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    size_t len = 0;
    const char* data = luaL_checklstring(L, 2, &len);
    std::string dir = getSandboxDir(L);
    std::string full = safePath(dir, name);
    if (full.empty()) {
        luaL_error(L, "filesystem.append: invalid path '%s'", name);
        return 0;
    }
    std::ofstream f(full, std::ios::binary | std::ios::app);
    if (!f.is_open()) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "open_failed");
        return 2;
    }
    f.write(data, static_cast<std::streamsize>(len));
    lua_pushboolean(L, 1);
    return 1;
}

// ============ filesystem.exists(name) ============
static int l_fs_exists(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    std::string dir = getSandboxDir(L);
    std::string full = safePath(dir, name);
    if (full.empty()) {
        lua_pushboolean(L, 0);
        return 1;
    }
    std::error_code ec;
    bool ex = fs::exists(full, ec);
    lua_pushboolean(L, ex ? 1 : 0);
    return 1;
}

// ============ client.log(msg) ============
static int l_client_log(lua_State* L) {
    return l_log(L);
}

// ============ client.add_event_callback(event, fn) ============
// 把 fn 存到 _EZCS2_CALLBACKS[event] 数组末尾
static int l_client_add_event_callback(lua_State* L) {
    const char* evt = luaL_checkstring(L, 1);
    luaL_checktype(L, 2, LUA_TFUNCTION);

    lua_getglobal(L, "_EZCS2_CALLBACKS");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_setglobal(L, "_EZCS2_CALLBACKS");
        lua_getglobal(L, "_EZCS2_CALLBACKS");
    }
    lua_getfield(L, -1, evt);
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_setfield(L, -2, evt);
        lua_getfield(L, -1, evt);
    }
    lua_Integer n = luaL_len(L, -1);
    lua_pushvalue(L, 2);            // 复制 fn
    lua_rawseti(L, -2, static_cast<int>(n + 1));  // callbacks[n+1] = fn
    lua_pop(L, 2);                  // pop callbacks[event] 和 _EZCS2_CALLBACKS
    return 0;
}

// ============ database.save(key, value) ============
static int l_db_save(lua_State* L) {
    const char* key = luaL_checkstring(L, 1);
    const char* val = luaL_checkstring(L, 2);
    lua_getglobal(L, "_EZCS2_KV");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_setglobal(L, "_EZCS2_KV");
        lua_getglobal(L, "_EZCS2_KV");
    }
    lua_pushstring(L, val);
    lua_setfield(L, -2, key);
    lua_pop(L, 1);
    lua_pushboolean(L, 1);
    lua_setglobal(L, "_EZCS2_KV_DIRTY");
    return 0;
}

// ============ database.load(key) ============
static int l_db_load(lua_State* L) {
    const char* key = luaL_checkstring(L, 1);
    lua_getglobal(L, "_EZCS2_KV");
    if (!lua_istable(L, -1)) {
        lua_pushnil(L);
        return 1;
    }
    lua_getfield(L, -1, key);
    return 1;
}

LuaSandbox::LuaSandbox() = default;

LuaSandbox::~LuaSandbox() {
    shutdown();
}

bool LuaSandbox::initialize(const std::string& scriptsDir) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (initialized_.load()) return true;

    scriptsDir_ = scriptsDir;
    kvStorePath_ = scriptsDir + "\\_state.json";

    L_ = luaL_newstate();
    if (!L_) {
        LOG_ERROR("LuaSandbox: luaL_newstate failed");
        return false;
    }
    luaL_openlibs(L_);

    // 存 sandbox 指针 + 目录到 registry
    lua_pushlightuserdata(L_, this);
    lua_setfield(L_, LUA_REGISTRYINDEX, "_EZCS2_SANDBOX_PTR");
    lua_pushstring(L_, scriptsDir.c_str());
    lua_setfield(L_, LUA_REGISTRYINDEX, "_EZCS2_SANDBOX_DIR");

    // 初始化回调表
    lua_newtable(L_);
    lua_setglobal(L_, "_EZCS2_CALLBACKS");

    // 初始化 KV 表
    lua_newtable(L_);
    lua_setglobal(L_, "_EZCS2_KV");
    lua_pushboolean(L_, 0);
    lua_setglobal(L_, "_EZCS2_KV_DIRTY");

    quarantineUnsafeGlobals();
    registerSandboxGlobals();
    loadKvStore();

    // 确保脚本目录存在
    std::error_code ec;
    fs::create_directories(scriptsDir_, ec);

    initialized_.store(true);
    LOG_INFO("LuaSandbox initialized, scripts dir: " + scriptsDir);
    return true;
}

void LuaSandbox::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_.load()) return;
    if (L_) {
        saveKvStore();
        lua_close(L_);
        L_ = nullptr;
    }
    initialized_.store(false);
    loadedScripts_.clear();
    loadedCount_ = 0;
    failedCount_ = 0;
    LOG_INFO("LuaSandbox shutdown");
}

void LuaSandbox::quarantineUnsafeGlobals() {
    // 移除 package 库（禁止 require 外部模块）
    lua_pushnil(L_);
    lua_setglobal(L_, "package");
    // 移除 io 库（filesystem API 由沙盒白名单提供）
    lua_pushnil(L_);
    lua_setglobal(L_, "io");
    // 移除 os 库中危险函数，保留 os.time / os.clock / os.date
    lua_getglobal(L_, "os");
    if (lua_istable(L_, -1)) {
        lua_pushnil(L_); lua_setfield(L_, -2, "exit");
        lua_pushnil(L_); lua_setfield(L_, -2, "execute");
        lua_pushnil(L_); lua_setfield(L_, -2, "remove");
        lua_pushnil(L_); lua_setfield(L_, -2, "rename");
        lua_pushnil(L_); lua_setfield(L_, -2, "getenv");
        lua_pushnil(L_); lua_setfield(L_, -2, "tmpname");
    }
    lua_pop(L_, 1);
    // 移除 debug 库（防止脚本读取沙盒内部状态）
    lua_pushnil(L_);
    lua_setglobal(L_, "debug");
    // 移除 loadfile / dofile（脚本只能通过 loadAllScripts 加载）
    lua_pushnil(L_);
    lua_setglobal(L_, "loadfile");
    lua_pushnil(L_);
    lua_setglobal(L_, "dofile");
}

void LuaSandbox::registerSandboxGlobals() {
    // log
    lua_pushcfunction(L_, l_log);
    lua_setglobal(L_, "log");

    // utils 表
    lua_newtable(L_);
    lua_pushcfunction(L_, l_utils_random);
    lua_setfield(L_, -2, "random");
    lua_pushcfunction(L_, l_utils_clamp);
    lua_setfield(L_, -2, "clamp");
    lua_pushcfunction(L_, l_utils_lerp);
    lua_setfield(L_, -2, "lerp");
    lua_setglobal(L_, "utils");

    // filesystem 表
    lua_newtable(L_);
    lua_pushcfunction(L_, l_fs_read);
    lua_setfield(L_, -2, "read");
    lua_pushcfunction(L_, l_fs_write);
    lua_setfield(L_, -2, "write");
    lua_pushcfunction(L_, l_fs_append);
    lua_setfield(L_, -2, "append");
    lua_pushcfunction(L_, l_fs_exists);
    lua_setfield(L_, -2, "exists");
    lua_setglobal(L_, "filesystem");

    // client 表
    lua_newtable(L_);
    lua_pushcfunction(L_, l_client_log);
    lua_setfield(L_, -2, "log");
    lua_pushcfunction(L_, l_client_add_event_callback);
    lua_setfield(L_, -2, "add_event_callback");
    lua_setglobal(L_, "client");

    // database 表
    lua_newtable(L_);
    lua_pushcfunction(L_, l_db_save);
    lua_setfield(L_, -2, "save");
    lua_pushcfunction(L_, l_db_load);
    lua_setfield(L_, -2, "load");
    lua_setglobal(L_, "database");
}

int LuaSandbox::loadAllScripts() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!L_) return -1;
    loadedScripts_.clear();
    loadedCount_ = 0;
    failedCount_ = 0;

    std::error_code ec;
    if (!fs::exists(scriptsDir_, ec)) {
        LOG_WARNING("LuaSandbox: scripts dir not exists: " + scriptsDir_);
        return 0;
    }

    std::vector<std::string> files;
    for (auto& entry : fs::directory_iterator(scriptsDir_, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ".lua") {
            files.push_back(entry.path().string());
        }
    }
    std::sort(files.begin(), files.end());

    for (const auto& file : files) {
        std::string name = fs::path(file).filename().string();
        if (luaL_dofile(L_, file.c_str()) != LUA_OK) {
            const char* err = lua_tostring(L_, -1);
            LOG_WARNING(std::string("LuaSandbox: load failed: ") + name + " - " + (err ? err : "unknown"));
            lua_pop(L_, 1);
            ++failedCount_;
            continue;
        }
        loadedScripts_.push_back(name);
        ++loadedCount_;
        LOG_INFO(std::string("LuaSandbox: loaded ") + name);
    }
    LOG_INFO("LuaSandbox: loaded " + std::to_string(loadedCount_) + " scripts, "
             + std::to_string(failedCount_) + " failed");
    return loadedCount_;
}

int LuaSandbox::reload() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_.load()) return -1;
    // 重新初始化整个 lua_State（最干净的重载方式）
    if (L_) {
        saveKvStore();
        lua_close(L_);
        L_ = nullptr;
    }
    initialized_.store(false);

    L_ = luaL_newstate();
    if (!L_) return -1;
    luaL_openlibs(L_);
    lua_pushlightuserdata(L_, this);
    lua_setfield(L_, LUA_REGISTRYINDEX, "_EZCS2_SANDBOX_PTR");
    lua_pushstring(L_, scriptsDir_.c_str());
    lua_setfield(L_, LUA_REGISTRYINDEX, "_EZCS2_SANDBOX_DIR");
    lua_newtable(L_);
    lua_setglobal(L_, "_EZCS2_CALLBACKS");
    lua_newtable(L_);
    lua_setglobal(L_, "_EZCS2_KV");
    lua_pushboolean(L_, 0);
    lua_setglobal(L_, "_EZCS2_KV_DIRTY");
    quarantineUnsafeGlobals();
    registerSandboxGlobals();
    loadKvStore();
    initialized_.store(true);
    return loadAllScripts();
}

void LuaSandbox::pushJsonAsTable(const std::string& jsonStr) {
    if (jsonStr.empty()) {
        lua_newtable(L_);
        return;
    }
    try {
        json j = json::parse(jsonStr);
        std::function<void(const json&)> push = [&](const json& v) {
            if (v.is_object()) {
                lua_newtable(L_);
                for (auto it = v.begin(); it != v.end(); ++it) {
                    push(it.value());
                    lua_setfield(L_, -2, it.key().c_str());
                }
            } else if (v.is_array()) {
                lua_newtable(L_);
                int i = 1;
                for (const auto& el : v) {
                    push(el);
                    lua_rawseti(L_, -2, i++);
                }
            } else if (v.is_string()) {
                lua_pushstring(L_, v.get<std::string>().c_str());
            } else if (v.is_number_integer()) {
                lua_pushinteger(L_, v.get<lua_Integer>());
            } else if (v.is_number_float()) {
                lua_pushnumber(L_, v.get<lua_Number>());
            } else if (v.is_boolean()) {
                lua_pushboolean(L_, v.get<bool>() ? 1 : 0);
            } else {
                lua_pushnil(L_);
            }
        };
        push(j);
    } catch (...) {
        lua_newtable(L_);
    }
}

void LuaSandbox::pushSnapshotTable(const CompetitiveSnapshot& snap) {
    lua_newtable(L_);
    lua_pushstring(L_, snap.playerName.c_str());   lua_setfield(L_, -2, "playerName");
    lua_pushstring(L_, snap.steamId.c_str());      lua_setfield(L_, -2, "steamId");
    lua_pushstring(L_, snap.playerTeam.c_str());   lua_setfield(L_, -2, "playerTeam");
    lua_pushstring(L_, snap.activity.c_str());     lua_setfield(L_, -2, "activity");
    lua_pushstring(L_, snap.mapName.c_str());      lua_setfield(L_, -2, "mapName");
    lua_pushstring(L_, snap.mapPhase.c_str());     lua_setfield(L_, -2, "mapPhase");
    lua_pushstring(L_, snap.roundPhase.c_str());   lua_setfield(L_, -2, "roundPhase");
    lua_pushstring(L_, snap.roundWinner.c_str());  lua_setfield(L_, -2, "roundWinner");
    lua_pushinteger(L_, snap.roundNumber);         lua_setfield(L_, -2, "roundNumber");
    lua_pushinteger(L_, snap.ctScore);             lua_setfield(L_, -2, "ctScore");
    lua_pushinteger(L_, snap.tScore);              lua_setfield(L_, -2, "tScore");
    lua_pushinteger(L_, snap.kills);               lua_setfield(L_, -2, "kills");
    lua_pushinteger(L_, snap.deaths);              lua_setfield(L_, -2, "deaths");
    lua_pushinteger(L_, snap.assists);             lua_setfield(L_, -2, "assists");
    lua_pushinteger(L_, snap.mvps);                lua_setfield(L_, -2, "mvps");
    lua_pushinteger(L_, snap.health);              lua_setfield(L_, -2, "health");
    lua_pushinteger(L_, snap.armor);               lua_setfield(L_, -2, "armor");
    lua_pushinteger(L_, snap.roundKills);          lua_setfield(L_, -2, "roundKills");
    lua_pushinteger(L_, snap.roundHeadshots);      lua_setfield(L_, -2, "roundHeadshots");
    lua_pushinteger(L_, snap.roundDamage);         lua_setfield(L_, -2, "roundDamage");
}

void LuaSandbox::triggerEvent(const std::string& eventType, const std::string& payloadJson) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!L_ || !initialized_.load()) return;

    lua_getglobal(L_, "_EZCS2_CALLBACKS");
    if (!lua_istable(L_, -1)) {
        lua_pop(L_, 1);
        return;
    }
    lua_getfield(L_, -1, eventType.c_str());
    if (!lua_istable(L_, -1)) {
        lua_pop(L_, 2);
        return;
    }
    lua_Integer n = luaL_len(L_, -1);
    if (n == 0) {
        lua_pop(L_, 2);
        return;
    }
    for (lua_Integer i = 1; i <= n; ++i) {
        lua_rawgeti(L_, -1, static_cast<int>(i));  // push callbacks[i]
        if (!lua_isfunction(L_, -1)) {
            lua_pop(L_, 1);
            continue;
        }
        pushJsonAsTable(payloadJson);
        int rc = lua_pcall(L_, 1, 0, 0);
        if (rc != LUA_OK) {
            const char* err = lua_tostring(L_, -1);
            LOG_WARNING(std::string("LuaSandbox: event ") + eventType + " callback #" +
                        std::to_string(i) + " error: " + (err ? err : "unknown"));
            lua_pop(L_, 1);
        }
    }
    lua_pop(L_, 2);  // pop callbacks[event], callbacks
}

std::vector<std::string> LuaSandbox::listLoadedScripts() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return loadedScripts_;
}

std::string LuaSandbox::statusJson() const {
    std::lock_guard<std::mutex> lock(mutex_);
    json j;
    j["initialized"] = initialized_.load();
    j["scriptsDir"] = scriptsDir_;
    j["loadedCount"] = loadedCount_;
    j["failedCount"] = failedCount_;
    json arr = json::array();
    for (const auto& s : loadedScripts_) arr.push_back(s);
    j["scripts"] = arr;
    j["events"] = { "map_load", "round_start", "round_end", "player_hurt", "player_death" };
    return j.dump();
}

void LuaSandbox::loadKvStore() {
    std::ifstream f(kvStorePath_, std::ios::binary);
    if (!f.is_open()) return;
    std::stringstream ss;
    ss << f.rdbuf();
    std::string content = ss.str();
    if (content.empty()) return;
    try {
        json kv = json::parse(content);
        lua_getglobal(L_, "_EZCS2_KV");
        if (!lua_istable(L_, -1)) {
            lua_pop(L_, 1);
            lua_newtable(L_);
            lua_setglobal(L_, "_EZCS2_KV");
            lua_getglobal(L_, "_EZCS2_KV");
        }
        for (auto it = kv.begin(); it != kv.end(); ++it) {
            if (it.value().is_string()) {
                lua_pushstring(L_, it.value().get<std::string>().c_str());
                lua_setfield(L_, -2, it.key().c_str());
            }
        }
        lua_pop(L_, 1);
    } catch (...) {
        // 损坏的 KV 文件忽略
    }
}

void LuaSandbox::saveKvStore() {
    if (!L_) return;
    lua_getglobal(L_, "_EZCS2_KV");
    if (!lua_istable(L_, -1)) {
        lua_pop(L_, 1);
        return;
    }
    json kv = json::object();
    lua_pushnil(L_);
    while (lua_next(L_, -2) != 0) {
        if (lua_type(L_, -2) == LUA_TSTRING && lua_type(L_, -1) == LUA_TSTRING) {
            const char* key = lua_tostring(L_, -2);
            const char* val = lua_tostring(L_, -1);
            if (key && val) kv[key] = val;
        }
        lua_pop(L_, 1);
    }
    lua_pop(L_, 1);
    std::ofstream f(kvStorePath_, std::ios::binary | std::ios::trunc);
    if (f.is_open()) {
        f << kv.dump(2);
    }
}

} // namespace ezcs2
