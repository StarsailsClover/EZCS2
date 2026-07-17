// EZCS2 Demo Parser Implementation
// 通过 CreateProcess 调用 scripts/parse_demo.py，捕获 stdout (JSON) 填充 MatchData。

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "DemoParser.hpp"
#include <Windows.h>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>
#include <sstream>
#include <cstdint>

namespace ezcs2 {

using json = nlohmann::json;

// 获取 EXE 所在目录（用于默认 scripts/parse_demo.py 查找）
static std::string getModuleDir() {
    char path[MAX_PATH] = {};
    HMODULE hm = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(&getModuleDir), &hm) && hm) {
        GetModuleFileNameA(hm, path, MAX_PATH);
        std::string s(path);
        size_t pos = s.find_last_of("\\/");
        return (pos != std::string::npos) ? s.substr(0, pos) : s;
    }
    return ".";
}

// 在 PATH 中查找 python.exe
static std::string findPython() {
    // 优先环境变量 PYTHON 或 PYTHON_EXE
    char buf[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableA("PYTHON", buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        DWORD attr = GetFileAttributesA(buf);
        if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
            return std::string(buf);
        }
    }
    n = GetEnvironmentVariableA("PYTHON_EXE", buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        DWORD attr = GetFileAttributesA(buf);
        if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
            return std::string(buf);
        }
    }
    // 依次尝试常见名字
    const char* candidates[] = {"python.exe", "python3.exe", "py.exe"};
    for (const char* c : candidates) {
        char out[MAX_PATH] = {};
        if (SearchPathA(nullptr, c, nullptr, MAX_PATH, out, nullptr)) {
            return std::string(out);
        }
    }
    return std::string();
}

// 子进程执行，分离 stdout/stderr。返回退出码。
static int runProcess(const std::string& cmdLine,
                      std::string& stdoutOut,
                      std::string& stderrOut,
                      DWORD timeoutMs = 60000) {
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = nullptr;

    HANDLE hChildStdoutRead = nullptr, hChildStdoutWrite = nullptr;
    HANDLE hChildStderrRead = nullptr, hChildStderrWrite = nullptr;
    if (!CreatePipe(&hChildStdoutRead, &hChildStdoutWrite, &sa, 0)) return -1;
    if (!CreatePipe(&hChildStderrRead, &hChildStderrWrite, &sa, 0)) {
        CloseHandle(hChildStdoutRead); CloseHandle(hChildStdoutWrite);
        return -1;
    }
    SetHandleInformation(hChildStdoutRead, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(hChildStderrRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = hChildStdoutWrite;
    si.hStdError = hChildStderrWrite;
    si.hStdInput = nullptr;
    PROCESS_INFORMATION pi{};

    std::vector<char> mutableCmd(cmdLine.begin(), cmdLine.end());
    mutableCmd.push_back(0);

    BOOL ok = CreateProcessA(nullptr,
                             mutableCmd.data(),
                             nullptr, nullptr,
                             TRUE,
                             CREATE_NO_WINDOW,
                             nullptr, nullptr,
                             &si, &pi);
    if (!ok) {
        DWORD err = GetLastError();
        CloseHandle(hChildStdoutRead); CloseHandle(hChildStdoutWrite);
        CloseHandle(hChildStderrRead); CloseHandle(hChildStderrWrite);
        stdoutOut = "";
        stderrOut = "CreateProcess failed, GLE=" + std::to_string(err);
        return -2;
    }

    CloseHandle(hChildStdoutWrite);
    CloseHandle(hChildStderrWrite);

    // 读 stdout + stderr
    auto readAll = [](HANDLE h, std::string& out) {
        char buf[4096];
        DWORD got = 0;
        while (ReadFile(h, buf, sizeof(buf), &got, nullptr) && got > 0) {
            out.append(buf, got);
        }
    };
    readAll(hChildStdoutRead, stdoutOut);
    readAll(hChildStderrRead, stderrOut);

    WaitForSingleObject(pi.hProcess, timeoutMs);
    DWORD exitCode = 0;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    CloseHandle(hChildStdoutRead);
    CloseHandle(hChildStderrRead);
    return static_cast<int>(exitCode);
}

// 转义路径用于命令行（含空格用双引号包裹）
static std::string quoteArg(const std::string& arg) {
    if (arg.find_first_of(" \t\"") == std::string::npos) return arg;
    std::string out = "\"";
    for (char c : arg) {
        if (c == '"') out.push_back('\\');
        out.push_back(c);
    }
    out.push_back('"');
    return out;
}

DemoParser::DemoParser() {
    pythonPath_ = findPython();
    scriptPath_ = getModuleDir() + "\\scripts\\parse_demo.py";
}

DemoParser::~DemoParser() = default;

void DemoParser::setPythonPath(const std::string& path) { pythonPath_ = path; }
void DemoParser::setScriptPath(const std::string& path) { scriptPath_ = path; }

// 从 JSON 对象填充 MatchData
static void applyJsonToMatchData(const json& j, MatchData& out) {
    out.mapName = j.value("mapName", "");
    out.totalRounds = j.value("totalRounds", 0);

    out.players.clear();
    if (j.contains("players") && j["players"].is_array()) {
        for (const auto& p : j["players"]) {
            PlayerInfo pi;
            pi.name = p.value("name", "");
            pi.steamId = p.value("steamId", "");
            pi.team = p.value("team", 0);
            pi.kills = p.value("kills", 0);
            pi.deaths = p.value("deaths", 0);
            pi.assists = p.value("assists", 0);
            pi.totalDamage = p.value("totalDamage", 0);
            out.players.push_back(std::move(pi));
        }
    }

    out.rounds.clear();
    if (j.contains("rounds") && j["rounds"].is_array()) {
        for (const auto& r : j["rounds"]) {
            RoundEvent re;
            re.roundNumber = r.value("roundNumber", 0);
            re.startTick = r.value("startTick", static_cast<std::uint64_t>(0));
            re.endTick = r.value("endTick", static_cast<std::uint64_t>(0));
            re.winnerTeam = r.value("winnerTeam", 0);
            re.ctScoreEnd = r.value("ctScoreEnd", 0);
            re.tScoreEnd = r.value("tScoreEnd", 0);
            re.endReason = r.value("endReason", "");
            out.rounds.push_back(std::move(re));
        }
    }

    out.kills.clear();
    if (j.contains("kills") && j["kills"].is_array()) {
        for (const auto& k : j["kills"]) {
            KillEvent ke;
            ke.tick = k.value("tick", static_cast<std::uint64_t>(0));
            ke.roundNumber = k.value("roundNumber", 0);
            ke.attackerName = k.value("attackerName", "");
            ke.attackerSteamId = k.value("attackerSteamId", "");
            ke.victimName = k.value("victimName", "");
            ke.victimSteamId = k.value("victimSteamId", "");
            ke.weapon = k.value("weapon", "");
            ke.headshot = k.value("headshot", false);
            ke.attackerX = k.value("attackerX", 0.0f);
            ke.attackerY = k.value("attackerY", 0.0f);
            ke.attackerZ = k.value("attackerZ", 0.0f);
            ke.victimX = k.value("victimX", 0.0f);
            ke.victimY = k.value("victimY", 0.0f);
            ke.victimZ = k.value("victimZ", 0.0f);
            ke.attackerTeam = k.value("attackerTeam", 0);
            ke.victimTeam = k.value("victimTeam", 0);
            ke.assisterName = k.value("assisterName", "");
            ke.assisterSteamId = k.value("assisterSteamId", "");
            ke.openingKill = k.value("openingKill", false);
            out.kills.push_back(std::move(ke));
        }
    }

    out.damages.clear();
    if (j.contains("damages") && j["damages"].is_array()) {
        for (const auto& d : j["damages"]) {
            DamageEvent de;
            de.tick = d.value("tick", static_cast<std::uint64_t>(0));
            de.roundNumber = d.value("roundNumber", 0);
            de.attackerName = d.value("attackerName", "");
            de.attackerSteamId = d.value("attackerSteamId", "");
            de.victimName = d.value("victimName", "");
            de.victimSteamId = d.value("victimSteamId", "");
            de.weapon = d.value("weapon", "");
            de.damage = d.value("damage", 0);
            de.hitgroup = d.value("hitgroup", 0);
            out.damages.push_back(std::move(de));
        }
    }
}

std::string DemoParser::parse(const std::string& demoPath, MatchData& out) {
    out = MatchData{};

    if (pythonPath_.empty()) {
        return "python_not_found";
    }
    DWORD attr = GetFileAttributesA(scriptPath_.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) {
        return "script_not_found";
    }
    attr = GetFileAttributesA(demoPath.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) {
        return "demo_open_failed";
    }

    std::string cmd = quoteArg(pythonPath_) + " " + quoteArg(scriptPath_) + " " + quoteArg(demoPath);
    std::string so, se;
    int code = runProcess(cmd, so, se);
    if (code == -1 || code == -2) {
        return "python_exception";
    }
    if (code == 3) {
        // demoparser2 未装
        return "python_exception";
    }
    if (code == 4) {
        return "demo_open_failed";
    }
    if (code != 0) {
        return "python_exception";
    }

    try {
        json j = json::parse(so);
        applyJsonToMatchData(j, out);
    } catch (const std::exception& e) {
        // stderr 中可能有 demoparser 的 warning，已不影响整体
        (void)e;
        return "json_parse_failed";
    }
    return "ok";
}

std::string DemoParser::parseToJsonError(const std::string& demoPath, MatchData& out) {
    std::string status = parse(demoPath, out);
    if (status == "ok") return "";

    json err;
    err["rating"] = nullptr;
    err["rating_status"] = "insufficient_event_data";
    err["parse_status"] = status;
    if (status == "python_not_found") {
        err["explanation"] = "未找到 Python 解释器。请安装 Python 3 并加入 PATH，或设置 PYTHON 环境变量。";
    } else if (status == "script_not_found") {
        err["explanation"] = "未找到 scripts/parse_demo.py。请确保脚本随 EXE 一起分发。";
    } else if (status == "demo_open_failed") {
        err["explanation"] = "无法打开指定的 .dem 文件。请检查路径。";
    } else if (status == "python_exception") {
        err["explanation"] = "Python 脚本执行失败。请确认已运行 pip install demoparser2，并查看 stderr 日志。";
    } else if (status == "json_parse_failed") {
        err["explanation"] = "Python 输出不是合法 JSON。可能是 demoparser2 版本不兼容。";
    } else {
        err["explanation"] = "未知解析错误。";
    }
    return err.dump();
}

} // namespace ezcs2