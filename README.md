# EZCS2 - CS2 Training Tool

## Overview
EZCS2 is a pure training-oriented tool for CS2 players to improve their skills.

## Compliance Statement
- ✅ **Only local player data**
- ✅ **No enemy information**
- ✅ **No automation**
- ✅ **No memory writes**
- ✅ **Local-only operation**

## Features
1. **Counter-Strafe Training** - Real-time feedback on stopping accuracy
2. **GSI Integration** - Official CS2 Game State Integration
3. **Local MCP Service** - AI access to training data (localhost only)
4. **In-game Overlay** - ImGui-based transparent overlay

## Installation
1. Copy `gamestate_integration_ezcs2.cfg` to `Steam\steamapps\common\Counter-Strike Global Offensive\game\csgo\cfg\`
2. Launch CS2
3. Run EZCS2.exe
4. Press **Insert** to toggle overlay

## Configuration
Edit `config.json` to customize training parameters.

## MCP Endpoints
- `POST /tools/get_current_game_state` - Get current local player state
- `POST /tools/send_in_game_message` - Send training feedback message
- `GET /tools/get_training_stats` - Get session statistics

## Development
Built with C++17, ImGui, and httplib.

## License
MIT License - For training and educational purposes only.