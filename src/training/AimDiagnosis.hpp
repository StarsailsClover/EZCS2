#pragma once
#include <string>
#include <vector>
#include "CounterStrafeTrainer.hpp"
#include "PreaimTrainer.hpp"
#include "BallisticVisualizer.hpp"

namespace ezcs2 {

class AimDiagnosis {
public:
    struct DiagnosisResult {
        std::string summary;
        std::vector<std::string> weaknesses;
        std::vector<std::string> strengths;
        std::vector<std::string> advice;
    };

    static DiagnosisResult Analyze(const CounterStrafeResult& cs, const PreaimResult& preaim, float controlScore) {
        DiagnosisResult result;
        
        // Analyze Counter-Strafe
        if (cs.totalShots > 10) {
            float perfectRate = static_cast<float>(cs.perfectStops) / cs.totalShots;
            if (perfectRate < 0.6f) {
                result.weaknesses.push_back("急停不到位 (Perfect率低于60%)");
                result.advice.push_back("加强急停训练，开枪前确保速度降至5以下。");
            } else {
                result.strengths.push_back("急停基本功扎实");
            }
        }
        
        // Analyze Preaim
        if (preaim.totalChecks > 100) {
            float perfectRate = static_cast<float>(preaim.perfectCount) / preaim.totalChecks;
            if (perfectRate < 0.5f) {
                result.weaknesses.push_back("预瞄高度控制差 (经常看地/看天)");
                result.advice.push_back("跑图时保持准星在爆头线高度。");
            } else {
                result.strengths.push_back("预瞄高度稳定");
            }
        }
        
        // Analyze Spray Control
        if (controlScore > 0) {
            if (controlScore < 50.0f) {
                result.weaknesses.push_back("控枪/压枪能力不足");
                result.advice.push_back("练习主武器的前10发压枪轨迹。");
            } else if (controlScore > 80.0f) {
                result.strengths.push_back("压枪控制优秀");
            }
        }
        
        if (result.weaknesses.empty()) {
            result.summary = "当前状态良好，各项指标均衡。";
        } else {
            result.summary = "发现" + std::to_string(result.weaknesses.size()) + "项明显短板，建议针对性训练。";
        }
        
        return result;
    }
};

} // namespace ezcs2