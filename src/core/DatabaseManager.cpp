#include "DatabaseManager.hpp"
#include <sqlite3.h>
#include <iostream>
#include <fstream>
#include <cstring>
#include <string>
#include <ctime>

namespace ezcs2 {

DatabaseManager::DatabaseManager() : db(nullptr) {}

DatabaseManager::~DatabaseManager() {
    shutdown();
}

namespace {

// 通用查询回调：把每行拼成 | 分隔字符串压入 vector
int collectRowsCb(void* data, int argc, char** argv, char** colName) {
    auto* rows = static_cast<std::vector<std::vector<std::string>>*>(data);
    std::vector<std::string> row(argc);
    for (int i = 0; i < argc; i++) {
        row[i] = argv[i] ? argv[i] : "";
    }
    rows->push_back(std::move(row));
    return 0;
}

std::string sqlString(const std::string& s) {
    // 简单转义单引号，避免 SQL 注入
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('\'');
    for (char c : s) {
        if (c == '\'') out += "''";
        else out.push_back(c);
    }
    out.push_back('\'');
    return out;
}

} // namespace

bool DatabaseManager::initialize(const std::string& dbPath) {
    int rc = sqlite3_open(dbPath.c_str(), &db);
    if (rc != SQLITE_OK) {
        std::cerr << "Cannot open database: " << sqlite3_errmsg(db) << std::endl;
        return false;
    }

    // sessions 表（完整列，与 TrainingSession 对齐）
    const char* createSessions =
        "CREATE TABLE IF NOT EXISTS sessions ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "start_time DATETIME DEFAULT CURRENT_TIMESTAMP,"
        "end_time DATETIME,"
        "duration INTEGER DEFAULT 0,"
        "total_shots INTEGER DEFAULT 0,"
        "perfect_stops INTEGER DEFAULT 0,"
        "good_stops INTEGER DEFAULT 0,"
        "moving_shots INTEGER DEFAULT 0,"
        "average_speed REAL DEFAULT 0,"
        "cs_score REAL DEFAULT 0,"
        "preaim_accuracy REAL DEFAULT 0,"
        "average_deviation REAL DEFAULT 0,"
        "preaim_checks INTEGER DEFAULT 0,"
        "rounds_played INTEGER DEFAULT 0,"
        "kills INTEGER DEFAULT 0,"
        "deaths INTEGER DEFAULT 0,"
        "kdr REAL DEFAULT 0"
        ");";

    char* errMsg = nullptr;
    rc = sqlite3_exec(db, createSessions, nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        std::cerr << "SQL error (sessions): " << (errMsg ? errMsg : "?") << std::endl;
        if (errMsg) sqlite3_free(errMsg);
        return false;
    }

    // shots 表（与 ShotRecord 对齐）
    const char* createShots =
        "CREATE TABLE IF NOT EXISTS shots ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "session_id INTEGER NOT NULL,"
        "timestamp DATETIME DEFAULT CURRENT_TIMESTAMP,"
        "pos_x REAL, pos_y REAL, pos_z REAL,"
        "view_pitch REAL, view_yaw REAL,"
        "horizontal_speed REAL,"
        "was_moving INTEGER DEFAULT 0,"
        "deviation REAL,"
        "weapon_id INTEGER,"
        "FOREIGN KEY(session_id) REFERENCES sessions(id)"
        ");";
    rc = sqlite3_exec(db, createShots, nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        std::cerr << "SQL error (shots): " << (errMsg ? errMsg : "?") << std::endl;
        if (errMsg) sqlite3_free(errMsg);
        return false;
    }

    // 索引
    sqlite3_exec(db, "CREATE INDEX IF NOT EXISTS idx_shots_session ON shots(session_id);",
                 nullptr, nullptr, nullptr);

    return true;
}

void DatabaseManager::shutdown() {
    if (db) {
        sqlite3_close(db);
        db = nullptr;
    }
}

bool DatabaseManager::isInitialized() const {
    return db != nullptr;
}

int DatabaseManager::startSession() {
    if (!db) return -1;
    const char* sql = "INSERT INTO sessions DEFAULT VALUES;";
    sqlite3_exec(db, sql, nullptr, nullptr, nullptr);
    return static_cast<int>(sqlite3_last_insert_rowid(db));
}

void DatabaseManager::endSession(int sessionId, const TrainingSession& stats) {
    if (!db || sessionId < 0) return;
    std::string sql = "UPDATE sessions SET "
        "end_time = datetime('now'),"
        "duration = " + std::to_string(stats.durationSeconds) + ","
        "total_shots = " + std::to_string(stats.totalShots) + ","
        "perfect_stops = " + std::to_string(stats.perfectStops) + ","
        "good_stops = " + std::to_string(stats.goodStops) + ","
        "moving_shots = " + std::to_string(stats.movingShots) + ","
        "average_speed = " + std::to_string(stats.averageSpeed) + ","
        "cs_score = " + std::to_string(stats.csScore) + ","
        "preaim_accuracy = " + std::to_string(stats.preaimAccuracy) + ","
        "average_deviation = " + std::to_string(stats.averageDeviation) + ","
        "preaim_checks = " + std::to_string(stats.preaimChecks) + ","
        "rounds_played = " + std::to_string(stats.roundsPlayed) + ","
        "kills = " + std::to_string(stats.kills) + ","
        "deaths = " + std::to_string(stats.deaths) + ","
        "kdr = " + std::to_string(stats.kdr) +
        " WHERE id = " + std::to_string(sessionId) + ";";
    sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr);
}

void DatabaseManager::recordShot(int sessionId, const ShotRecord& record) {
    if (!db || sessionId < 0) return;
    // 使用 prepared statement 避免浮点格式问题
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "INSERT INTO shots (session_id, pos_x, pos_y, pos_z, view_pitch, view_yaw, "
        "horizontal_speed, was_moving, deviation, weapon_id) "
        "VALUES (?,?,?,?,?,?,?,?,?,?);";
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) return;
    sqlite3_bind_int(stmt, 1, sessionId);
    sqlite3_bind_double(stmt, 2, record.position[0]);
    sqlite3_bind_double(stmt, 3, record.position[1]);
    sqlite3_bind_double(stmt, 4, record.position[2]);
    sqlite3_bind_double(stmt, 5, record.viewAngles[0]);
    sqlite3_bind_double(stmt, 6, record.viewAngles[1]);
    sqlite3_bind_double(stmt, 7, record.horizontalSpeed);
    sqlite3_bind_int(stmt, 8, record.wasMoving ? 1 : 0);
    sqlite3_bind_double(stmt, 9, record.deviation);
    sqlite3_bind_int(stmt, 10, record.weaponId);
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);
}

namespace {

TrainingSession parseSessionRow(const std::vector<std::string>& row) {
    TrainingSession s{};
    auto get = [&](size_t i) -> const std::string& {
        static const std::string empty;
        return i < row.size() ? row[i] : empty;
    };
    auto toi = [&](size_t i) -> int { try { return std::stoi(get(i)); } catch (...) { return 0; } };
    auto tof = [&](size_t i) -> float { try { return std::stof(get(i)); } catch (...) { return 0.0f; } };
    s.id = toi(0);
    s.startTime = get(1);
    s.endTime = get(2);
    s.durationSeconds = toi(3);
    s.totalShots = toi(4);
    s.perfectStops = toi(5);
    s.goodStops = toi(6);
    s.movingShots = toi(7);
    s.averageSpeed = tof(8);
    s.csScore = tof(9);
    s.preaimAccuracy = tof(10);
    s.averageDeviation = tof(11);
    s.preaimChecks = toi(12);
    s.roundsPlayed = toi(13);
    s.kills = toi(14);
    s.deaths = toi(15);
    s.kdr = tof(16);
    return s;
}

} // namespace

std::vector<TrainingSession> DatabaseManager::getSessions(int limit) {
    std::vector<TrainingSession> result;
    if (!db) return result;
    std::string sql = "SELECT id, start_time, end_time, duration, total_shots, "
        "perfect_stops, good_stops, moving_shots, average_speed, cs_score, "
        "preaim_accuracy, average_deviation, preaim_checks, rounds_played, "
        "kills, deaths, kdr FROM sessions ORDER BY id DESC LIMIT "
        + std::to_string(limit) + ";";
    std::vector<std::vector<std::string>> rows;
    char* errMsg = nullptr;
    sqlite3_exec(db, sql.c_str(), collectRowsCb, &rows, &errMsg);
    if (errMsg) sqlite3_free(errMsg);
    for (const auto& row : rows) {
        result.push_back(parseSessionRow(row));
    }
    return result;
}

std::vector<ShotRecord> DatabaseManager::getShots(int sessionId) {
    std::vector<ShotRecord> result;
    if (!db) return result;
    std::string sql = "SELECT id, session_id, timestamp, pos_x, pos_y, pos_z, "
        "view_pitch, view_yaw, horizontal_speed, was_moving, deviation, weapon_id "
        "FROM shots WHERE session_id = " + std::to_string(sessionId) +
        " ORDER BY id ASC LIMIT 500;";
    std::vector<std::vector<std::string>> rows;
    char* errMsg = nullptr;
    sqlite3_exec(db, sql.c_str(), collectRowsCb, &rows, &errMsg);
    if (errMsg) sqlite3_free(errMsg);
    for (const auto& row : rows) {
        ShotRecord r{};
        auto get = [&](size_t i) -> const std::string& {
            static const std::string empty;
            return i < row.size() ? row[i] : empty;
        };
        auto toi = [&](size_t i) -> int { try { return std::stoi(get(i)); } catch (...) { return 0; } };
        auto tof = [&](size_t i) -> float { try { return std::stof(get(i)); } catch (...) { return 0.0f; } };
        r.id = toi(0);
        r.sessionId = toi(1);
        r.timestamp = get(2);
        r.position[0] = tof(3);
        r.position[1] = tof(4);
        r.position[2] = tof(5);
        r.viewAngles[0] = tof(6);
        r.viewAngles[1] = tof(7);
        r.horizontalSpeed = tof(8);
        r.wasMoving = toi(9) != 0;
        r.deviation = tof(10);
        r.weaponId = toi(11);
        result.push_back(r);
    }
    return result;
}

TrainingSession DatabaseManager::getStatsSummary() {
    TrainingSession summary{};
    if (!db) return summary;
    // 聚合所有会话
    std::string sql = "SELECT COUNT(*), COALESCE(SUM(duration),0), "
        "COALESCE(SUM(total_shots),0), COALESCE(SUM(perfect_stops),0), "
        "COALESCE(SUM(good_stops),0), COALESCE(SUM(moving_shots),0), "
        "COALESCE(AVG(average_speed),0), COALESCE(AVG(cs_score),0), "
        "COALESCE(AVG(preaim_accuracy),0), COALESCE(AVG(average_deviation),0), "
        "COALESCE(SUM(preaim_checks),0), COALESCE(SUM(rounds_played),0), "
        "COALESCE(SUM(kills),0), COALESCE(SUM(deaths),0) FROM sessions;";
    std::vector<std::vector<std::string>> rows;
    char* errMsg = nullptr;
    sqlite3_exec(db, sql.c_str(), collectRowsCb, &rows, &errMsg);
    if (errMsg) sqlite3_free(errMsg);
    if (!rows.empty() && !rows[0].empty()) {
        const auto& r = rows[0];
        auto toi = [&](size_t i) -> int { try { return i < r.size() ? std::stoi(r[i]) : 0; } catch (...) { return 0; } };
        auto tof = [&](size_t i) -> float { try { return i < r.size() ? std::stof(r[i]) : 0.0f; } catch (...) { return 0.0f; } };
        summary.id = toi(0);                    // 会话总数
        summary.durationSeconds = toi(1);       // 总训练时长
        summary.totalShots = toi(2);
        summary.perfectStops = toi(3);
        summary.goodStops = toi(4);
        summary.movingShots = toi(5);
        summary.averageSpeed = tof(6);
        summary.csScore = tof(7);
        summary.preaimAccuracy = tof(8);
        summary.averageDeviation = tof(9);
        summary.preaimChecks = toi(10);
        summary.roundsPlayed = toi(11);
        summary.kills = toi(12);
        summary.deaths = toi(13);
        summary.kdr = (summary.deaths > 0) ? static_cast<float>(summary.kills) / summary.deaths
                                            : static_cast<float>(summary.kills);
    }
    return summary;
}

bool DatabaseManager::exportToCSV(int sessionId, const std::string& filepath) {
    if (!db) return false;
    auto shots = getShots(sessionId);
    std::ofstream out(filepath);
    if (!out.is_open()) return false;
    out << "id,session_id,timestamp,pos_x,pos_y,pos_z,view_pitch,view_yaw,"
        << "horizontal_speed,was_moving,deviation,weapon_id\n";
    for (const auto& s : shots) {
        out << s.id << ',' << s.sessionId << ',' << s.timestamp << ','
            << s.position[0] << ',' << s.position[1] << ',' << s.position[2] << ','
            << s.viewAngles[0] << ',' << s.viewAngles[1] << ','
            << s.horizontalSpeed << ',' << (s.wasMoving ? 1 : 0) << ','
            << s.deviation << ',' << s.weaponId << '\n';
    }
    return true;
}

int DatabaseManager::cleanupOldData(int daysAgo) {
    if (!db) return 0;
    std::string sql = "DELETE FROM shots WHERE session_id IN ("
        "SELECT id FROM sessions WHERE start_time < datetime('now', '-"
        + std::to_string(daysAgo) + " days'));";
    sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr);
    sql = "DELETE FROM sessions WHERE start_time < datetime('now', '-"
        + std::to_string(daysAgo) + " days');";
    sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr);
    return static_cast<int>(sqlite3_changes(db));
}

} // namespace ezcs2
