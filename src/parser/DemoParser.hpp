#pragma once

// EZCS2 Demo Parser
// 通过 subprocess 调用 scripts/parse_demo.py (demoparser2) 解析 CS2 .dem 文件，
// 把输出 JSON 反序列化为 RatingEngine::MatchData 结构。
//
// 合规性说明：
// - 仅处理 CS2 官方 .dem 文件
// - 不进行任何内存注入或进程操作
// - 解析结果仅供 D-S++ 评分算法使用

#include <string>
#include "../rating/RatingEngine.hpp"

namespace ezcs2 {

class DemoParser {
public:
    DemoParser();
    ~DemoParser();

    /**
     * @brief 设置 Python 解释器路径 (默认从 PATH 查找 python)
     */
    void setPythonPath(const std::string& path);

    /**
     * @brief 设置 parse_demo.py 脚本路径
     *        默认在 EXE 同级 scripts/parse_demo.py 查找
     */
    void setScriptPath(const std::string& path);

    /**
     * @brief 解析 demo 文件为 MatchData
     * @param demoPath .dem 文件绝对路径
     * @param out      输出 MatchData
     * @return 解析状态: "ok" / "python_not_found" / "script_not_found" /
     *                  "demo_open_failed" / "python_exception" / "json_parse_failed"
     */
    std::string parse(const std::string& demoPath, MatchData& out);

    /**
     * @brief 便捷方法：解析后返回 JSON 错误对象（供 API 直接返回）
     *        成功时返回空字符串
     */
    std::string parseToJsonError(const std::string& demoPath, MatchData& out);

private:
    std::string pythonPath_;
    std::string scriptPath_;
};

} // namespace ezcs2