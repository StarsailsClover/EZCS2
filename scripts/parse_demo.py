#!/usr/bin/env python3
"""
EZCS2 Demo Parser

解析 CS2 .dem 文件，输出与 EZCS2 src/rating/RatingEngine.hpp 中 MatchData
结构对应的 JSON 到 stdout。供 EZCS2_External 通过 subprocess 调用。

依赖: demoparser2 (pip install demoparser2)

用法:
    python parse_demo.py <demo_path>

退出码:
    0  成功
    2  参数错误
    3  缺少依赖
    4  打开 demo 失败
    5  解析失败
"""
import sys
import json


def main():
    if len(sys.argv) < 2:
        sys.stderr.write("Usage: parse_demo.py <demo_path>\n")
        sys.exit(2)

    demo_path = sys.argv[1]

    try:
        from demoparser2 import Demo
    except ImportError:
        sys.stderr.write("demoparser2 not installed. Run: pip install demoparser2\n")
        sys.exit(3)

    try:
        demo = Demo(demo_path)
    except Exception as e:
        sys.stderr.write("Failed to open demo: " + str(e) + "\n")
        sys.exit(4)

    result = {
        "mapName": "",
        "players": [],
        "rounds": [],
        "kills": [],
        "damages": [],
        "totalRounds": 0,
    }

    # 地图名
    try:
        header = demo.header
        if hasattr(header, "map_name"):
            result["mapName"] = str(header.map_name or "")
        elif isinstance(header, dict):
            result["mapName"] = str(header.get("map_name", "") or header.get("mapname", "") or "")
    except Exception:
        pass

    # 玩家表（从事件提取，按 steamid 去重）
    steam_to_info = {}

    def extract_player(name, steamid, team=None):
        if not steamid:
            return None
        info = steam_to_info.get(steamid)
        if info is None:
            info = {"name": str(name or ""), "steamId": str(steamid), "team": int(team or 0),
                    "kills": 0, "deaths": 0, "assists": 0, "totalDamage": 0}
            steam_to_info[steamid] = info
        return info

    # ---- player_death 事件 -> kills ----
    try:
        death_df = demo.parse_events("player_death")
        for _, row in death_df.iterrows():
            attacker_steam = str(getattr(row, "attacker_steamid", "") or
                                 getattr(row, "attacker_steam64id", "") or "")
            victim_steam = str(getattr(row, "victim_steamid", "") or
                               getattr(row, "victim_steam64id", "") or "")
            attacker_name = str(getattr(row, "attacker_name", "") or "")
            victim_name = str(getattr(row, "victim_name", "") or "")
            weapon = str(getattr(row, "weapon", "") or "")
            headshot = bool(getattr(row, "headshot", False))
            tick = int(getattr(row, "tick", 0) or 0)
            assister_steam = str(getattr(row, "assister_steamid", "") or "")
            assister_name = str(getattr(row, "assister_name", "") or "")

            kill = {
                "tick": tick,
                "roundNumber": 0,
                "attackerName": attacker_name,
                "attackerSteamId": attacker_steam,
                "victimName": victim_name,
                "victimSteamId": victim_steam,
                "weapon": weapon,
                "headshot": headshot,
                "attackerX": 0.0, "attackerY": 0.0, "attackerZ": 0.0,
                "victimX": 0.0, "victimY": 0.0, "victimZ": 0.0,
                "attackerTeam": 0, "victimTeam": 0,
                "assisterName": assister_name,
                "assisterSteamId": assister_steam,
                "openingKill": False,
            }
            result["kills"].append(kill)

            if attacker_steam:
                ap = extract_player(attacker_name, attacker_steam)
                if ap: ap["kills"] += 1
            if victim_steam:
                vp = extract_player(victim_name, victim_steam)
                if vp: vp["deaths"] += 1
            if assister_steam:
                xp = extract_player(assister_name, assister_steam)
                if xp: xp["assists"] += 1
    except Exception as e:
        sys.stderr.write("player_death parse warning: " + str(e) + "\n")

    # ---- player_hurt 事件 -> damages ----
    try:
        hurt_df = demo.parse_events("player_hurt")
        for _, row in hurt_df.iterrows():
            attacker_steam = str(getattr(row, "attacker_steamid", "") or "")
            victim_steam = str(getattr(row, "victim_steamid", "") or "")
            attacker_name = str(getattr(row, "attacker_name", "") or "")
            victim_name = str(getattr(row, "victim_name", "") or "")
            weapon = str(getattr(row, "weapon", "") or "")
            damage = int(getattr(row, "dmg_health", 0) or getattr(row, "damage", 0) or 0)
            hitgroup = int(getattr(row, "hitgroup", 0) or 0)
            tick = int(getattr(row, "tick", 0) or 0)
            result["damages"].append({
                "tick": tick,
                "roundNumber": 0,
                "attackerName": attacker_name,
                "attackerSteamId": attacker_steam,
                "victimName": victim_name,
                "victimSteamId": victim_steam,
                "weapon": weapon,
                "damage": damage,
                "hitgroup": hitgroup,
            })
            if attacker_steam:
                ap = extract_player(attacker_name, attacker_steam)
                if ap: ap["totalDamage"] += damage
    except Exception as e:
        sys.stderr.write("player_hurt parse warning: " + str(e) + "\n")

    # ---- round_start / round_end 事件 -> rounds ----
    try:
        try:
            rs_df = demo.parse_events("round_start")
            rs_ticks = [int(getattr(r, "tick", 0) or 0) for _, r in rs_df.iterrows()]
        except Exception:
            rs_ticks = []
        try:
            re_df = demo.parse_events("round_end")
        except Exception:
            re_df = None

        round_idx = 0
        if re_df is not None:
            for _, row in re_df.iterrows():
                round_idx += 1
                end_tick = int(getattr(row, "tick", 0) or 0)
                winner = getattr(row, "winner", None)
                try:
                    winner_int = int(winner)
                except Exception:
                    winner_int = 0
                reason = str(getattr(row, "reason", "") or "")
                start_tick = 0
                for t in rs_ticks:
                    if t <= end_tick:
                        start_tick = t
                    else:
                        break
                result["rounds"].append({
                    "roundNumber": round_idx,
                    "startTick": start_tick,
                    "endTick": end_tick,
                    "winnerTeam": winner_int,
                    "ctScoreEnd": 0,
                    "tScoreEnd": 0,
                    "endReason": reason,
                })
    except Exception as e:
        sys.stderr.write("round event parse warning: " + str(e) + "\n")

    result["totalRounds"] = len(result["rounds"])

    # ---- 把 kill/damage 的 roundNumber 按 round 边界映射 ----
    if result["rounds"]:
        rounds_sorted = sorted(result["rounds"], key=lambda r: r["startTick"])
        for ev in result["kills"] + result["damages"]:
            assigned = 0
            for r in rounds_sorted:
                if r["startTick"] <= ev["tick"] <= r["endTick"] or \
                   (r["endTick"] == 0 and ev["tick"] >= r["startTick"]):
                    assigned = r["roundNumber"]
                    break
                if r["startTick"] <= ev["tick"]:
                    assigned = r["roundNumber"]
            ev["roundNumber"] = assigned

    # ---- 玩家列表 ----
    result["players"] = list(steam_to_info.values())

    sys.stdout.write(json.dumps(result, default=str))
    sys.stdout.write("\n")


if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        sys.stderr.write("Fatal: " + str(e) + "\n")
        sys.exit(5)