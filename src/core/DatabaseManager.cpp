// EZCS2
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "DatabaseManager.hpp"
#include <sqlite3.h>
#include <iostream>
#include <cstring>

namespace ezcs2 {

class DatabaseManager::Impl {
public:
    sqlite3* db = nullptr;
    std::string dbPath;
    
    bool executeSQL(const std::string& sql) {
        char* errorMsg = nullptr;
        int result = sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &errorMsg);
        if (result != SQLITE_OK) {
            std::cerr << "SQL Error: " << errorMsg << std::endl;
            sqlite3_free(errorMsg);
            return false;
        }
        return true;
    }
    
    bool initializeTables() {
        // 创建会话�?        const char* createSessionsTable = R"(
            CREATE TABLE IF NOT EXISTS training_sessions (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                start_time DATETIME DEFAULT CURRENT_TIMESTAMP,
                end_time DATETIME,
                duration_seconds INTEGER DEFAULT 0,
                total_shots INTEGER DEFAULT 0,
                perfect_stops INTEGER DEFAULT 0,
                good_stops INTEGER DEFAULT 0,
                moving_shots INTEGER DEFAULT 0,
                average_speed REAL DEFAULT 0,
                cs_score REAL DEFAULT 0,
                preaim_accuracy REAL DEFAULT 0,
                average_deviation REAL DEFAULT 0,
                preaim_checks INTEGER DEFAULT 0,
                rounds_played INTEGER DEFAULT 0,
                kills INTEGER DEFAULT 0,
                deaths INTEGER DEFAULT 0,
                kdr REAL DEFAULT 0
            )
        )";
        
        if (!executeSQL(createSessionsTable)) {
            return false;
        }
        
        // 创建射击记录�?        const char* createShotsTable = R"(
            CREATE TABLE IF NOT EXISTS shot_records (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                session_id INTEGER,
                timestamp DATETIME DEFAULT CURRENT_TIMESTAMP,
                pos_x REAL DEFAULT 0,
                pos_y REAL DEFAULT 0,
                pos_z REAL DEFAULT 0,
                view_pitch REAL DEFAULT 0,
                view_yaw REAL DEFAULT 0,
                horizontal_speed REAL DEFAULT 0,
                was_moving INTEGER DEFAULT 0,
                deviation REAL DEFAULT 0,
                weapon_id INTEGER DEFAULT 0,
                FOREIGN KEY (session_id) REFERENCES training_sessions(id)
            )
        )";
        
        if (!executeSQL(createShotsTable)) {
            return false;
        }
        
        // 创建索引
        executeSQL("CREATE INDEX IF NOT EXISTS idx_shots_session ON shot_records(session_id)");
        executeSQL("CREATE INDEX IF NOT EXISTS idx_sessions_time ON training_sessions(start_time)");
        
        return true;
    }
};

DatabaseManager::DatabaseManager()
    : pImpl(new Impl())
{
}

DatabaseManager::~DatabaseManager() {
    shutdown();
}

bool DatabaseManager::initialize(const std::string& dbPath) {
    pImpl->dbPath = dbPath;
    
    int result = sqlite3_open(dbPath.c_str(), &pImpl->db);
    if (result != SQLITE_OK) {
        std::cerr << "Failed to open database: " << sqlite3_errmsg(pImpl->db) << std::endl;
        return false;
    }
    
    // 启用外键约束
    pImpl->executeSQL("PRAGMA foreign_keys = ON");
    
    // 初始化表
    if (!pImpl->initializeTables()) {
        sqlite3_close(pImpl->db);
        pImpl->db = nullptr;
        return false;
    }
    
    std::cout << "Database initialized: " << dbPath << std::endl;
    return true;
}

void DatabaseManager::shutdown() {
    if (pImpl->db) {
        sqlite3_close(pImpl->db);
        pImpl->db = nullptr;
    }
}

int DatabaseManager::startSession() {
    if (!pImpl->db) return -1;
    
    const char* sql = "INSERT INTO training_sessions DEFAULT VALUES";
    
    if (!pImpl->executeSQL(sql)) {
        return -1;
    }
    
    return static_cast<int>(sqlite3_last_insert_rowid(pImpl->db));
}

void DatabaseManager::endSession(int sessionId, const TrainingSession& stats) {
    if (!pImpl->db || sessionId < 0) return;
    
    std::string sql = "UPDATE training_sessions SET "
        "end_time = CURRENT_TIMESTAMP, "
        "duration_seconds = " + std::to_string(stats.durationSeconds) + ", "
        "total_shots = " + std::to_string(stats.totalShots) + ", "
        "perfect_stops = " + std::to_string(stats.perfectStops) + ", "
        "good_stops = " + std::to_string(stats.goodStops) + ", "
        "moving_shots = " + std::to_string(stats.movingShots) + ", "
        "average_speed = " + std::to_string(stats.averageSpeed) + ", "
        "cs_score = " + std::to_string(stats.csScore) + ", "
        "preaim_accuracy = " + std::to_string(stats.preaimAccuracy) + ", "
        "average_deviation = " + std::to_string(stats.averageDeviation) + ", "
        "preaim_checks = " + std::to_string(stats.preaimChecks) + ", "
        "rounds_played = " + std::to_string(stats.roundsPlayed) + ", "
        "kills = " + std::to_string(stats.kills) + ", "
        "deaths = " + std::to_string(stats.deaths) + ", "
        "kdr = " + std::to_string(stats.kdr) + " "
        "WHERE id = " + std::to_string(sessionId);
    
    pImpl->executeSQL(sql);
}

void DatabaseManager::recordShot(int sessionId, const ShotRecord& record) {
    if (!pImpl->db || sessionId < 0) return;
    
    std::string sql = "INSERT INTO shot_records (session_id, pos_x, pos_y, pos_z, "
        "view_pitch, view_yaw, horizontal_speed, was_moving, deviation, weapon_id) VALUES (" +
        std::to_string(sessionId) + ", " +
        std::to_string(record.position[0]) + ", " +
        std::to_string(record.position[1]) + ", " +
        std::to_string(record.position[2]) + ", " +
        std::to_string(record.viewAngles[0]) + ", " +
        std::to_string(record.viewAngles[1]) + ", " +
        std::to_string(record.horizontalSpeed) + ", " +
        (record.wasMoving ? "1" : "0") + ", " +
        std::to_string(record.deviation) + ", " +
        std::to_string(record.weaponId) + ")";
    
    pImpl->executeSQL(sql);
}

std::vector<TrainingSession> DatabaseManager::getSessions(int limit) {
    std::vector<TrainingSession> sessions;
    if (!pImpl->db) return sessions;
    
    std::string sql = "SELECT * FROM training_sessions ORDER BY start_time DESC LIMIT " +
                      std::to_string(limit);
    
    sqlite3_stmt* stmt;
    int result = sqlite3_prepare_v2(pImpl->db, sql.c_str(), -1, &stmt, nullptr);
    if (result != SQLITE_OK) {
        return sessions;
    }
    
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        TrainingSession session;
        session.id = sqlite3_column_int(stmt, 0);
        session.startTime = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        const char* endTime = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        if (endTime) session.endTime = endTime;
        session.durationSeconds = sqlite3_column_int(stmt, 3);
        session.totalShots = sqlite3_column_int(stmt, 4);
        session.perfectStops = sqlite3_column_int(stmt, 5);
        session.goodStops = sqlite3_column_int(stmt, 6);
        session.movingShots = sqlite3_column_int(stmt, 7);
        session.averageSpeed = sqlite3_column_double(stmt, 8);
        session.csScore = sqlite3_column_double(stmt, 9);
        session.preaimAccuracy = sqlite3_column_double(stmt, 10);
        session.averageDeviation = sqlite3_column_double(stmt, 11);
        session.preaimChecks = sqlite3_column_int(stmt, 12);
        session.roundsPlayed = sqlite3_column_int(stmt, 13);
        session.kills = sqlite3_column_int(stmt, 14);
        session.deaths = sqlite3_column_int(stmt, 15);
        session.kdr = sqlite3_column_double(stmt, 16);
        sessions.push_back(session);
    }
    
    sqlite3_finalize(stmt);
    return sessions;
}

std::vector<ShotRecord> DatabaseManager::getShots(int sessionId) {
    std::vector<ShotRecord> shots;
    if (!pImpl->db) return shots;
    
    std::string sql = "SELECT * FROM shot_records WHERE session_id = " +
                      std::to_string(sessionId) + " ORDER BY timestamp";
    
    sqlite3_stmt* stmt;
    int result = sqlite3_prepare_v2(pImpl->db, sql.c_str(), -1, &stmt, nullptr);
    if (result != SQLITE_OK) {
        return shots;
    }
    
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        ShotRecord record;
        record.id = sqlite3_column_int(stmt, 0);
        record.sessionId = sqlite3_column_int(stmt, 1);
        record.timestamp = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        record.position[0] = sqlite3_column_double(stmt, 3);
        record.position[1] = sqlite3_column_double(stmt, 4);
        record.position[2] = sqlite3_column_double(stmt, 5);
        record.viewAngles[0] = sqlite3_column_double(stmt, 6);
        record.viewAngles[1] = sqlite3_column_double(stmt, 7);
        record.horizontalSpeed = sqlite3_column_double(stmt, 8);
        record.wasMoving = sqlite3_column_int(stmt, 9) != 0;
        record.deviation = sqlite3_column_double(stmt, 10);
        record.weaponId = sqlite3_column_int(stmt, 11);
        shots.push_back(record);
    }
    
    sqlite3_finalize(stmt);
    return shots;
}

TrainingSession DatabaseManager::getOverallStats() {
    TrainingSession stats;
    if (!pImpl->db) return stats;
    
    const char* sql = R"(
        SELECT 
            SUM(duration_seconds),
            SUM(total_shots),
            SUM(perfect_stops),
            SUM(good_stops),
            SUM(moving_shots),
            AVG(average_speed),
            AVG(cs_score),
            AVG(preaim_accuracy),
            SUM(kills),
            SUM(deaths),
            AVG(kdr)
        FROM training_sessions
        WHERE end_time IS NOT NULL
    )";
    
    sqlite3_stmt* stmt;
    int result = sqlite3_prepare_v2(pImpl->db, sql, -1, &stmt, nullptr);
    if (result != SQLITE_OK) {
        return stats;
    }
    
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        stats.durationSeconds = sqlite3_column_int(stmt, 0);
        stats.totalShots = sqlite3_column_int(stmt, 1);
        stats.perfectStops = sqlite3_column_int(stmt, 2);
        stats.goodStops = sqlite3_column_int(stmt, 3);
        stats.movingShots = sqlite3_column_int(stmt, 4);
        stats.averageSpeed = sqlite3_column_double(stmt, 5);
        stats.csScore = sqlite3_column_double(stmt, 6);
        stats.preaimAccuracy = sqlite3_column_double(stmt, 7);
        stats.kills = sqlite3_column_int(stmt, 8);
        stats.deaths = sqlite3_column_int(stmt, 9);
        stats.kdr = sqlite3_column_double(stmt, 10);
    }
    
    sqlite3_finalize(stmt);
    return stats;
}

void DatabaseManager::cleanupOldData(int daysToKeep) {
    if (!pImpl->db) return;
    
    std::string sql = "DELETE FROM training_sessions WHERE start_time < datetime('now', '-" +
                      std::to_string(daysToKeep) + " days')";
    
    pImpl->executeSQL(sql);
    
    // 清理没有关联会话的射击记�?    pImpl->executeSQL("DELETE FROM shot_records WHERE session_id NOT IN (SELECT id FROM training_sessions)");
    
    // 压缩数据�?    pImpl->executeSQL("VACUUM");
}

} // namespace ezcs2
