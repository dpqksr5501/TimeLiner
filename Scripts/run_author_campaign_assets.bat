@echo off
"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%~dp0..\ArtisticSW2026.uproject" -run=pythonscript "-script=%~dp0author_campaign_assets.py" -log -nullrhi -nosound -unattended
