@echo off
rem Compila o servidor de teste, os robôs (bots.exe) e a simulação (sim.exe) no Windows. Rode no "x64 Native Tools Command Prompt for VS".
pushd "%~dp0"
set G=..\components\game
cl /nologo /std:c11 /O2 /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /I%G%\include main.c storage_file.c password_host.c %G%\world.c %G%\chunks.c %G%\fish.c %G%\items.c %G%\boat.c %G%\weapon.c %G%\brain.c %G%\path.c %G%\game.c /Fe:cananeia-host.exe ws2_32.lib
cl /nologo /std:c11 /O2 /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /I%G%\include bots.c /Fe:bots.exe ws2_32.lib
cl /nologo /std:c11 /O2 /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /I%G%\include sim.c storage_mem.c password_host.c %G%\world.c %G%\chunks.c %G%\fish.c %G%\items.c %G%\boat.c %G%\weapon.c %G%\brain.c %G%\path.c %G%\game.c /Fe:sim.exe
cl /nologo /std:c11 /O2 /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /I%G%\include mapa.c %G%\world.c /Fe:mapa.exe
cl /nologo /std:c11 /O2 /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /I%G%\include test_mapa.c %G%\world.c /Fe:test_mapa.exe
cl /nologo /std:c11 /O2 /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /I%G%\include test_brain.c %G%\brain.c /Fe:test_brain.exe
rem O test_favors, o test_market, o test_boss, o test_mobs, o test_steer e o test_pirates incluem o game.c inteiro (para mexer no estado por dentro): não passe o game.c de novo.
cl /nologo /std:c11 /O2 /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /I%G%\include test_favors.c storage_mem.c password_host.c %G%\world.c %G%\chunks.c %G%\fish.c %G%\items.c %G%\boat.c %G%\weapon.c %G%\brain.c %G%\path.c /Fe:test_favors.exe
cl /nologo /std:c11 /O2 /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /I%G%\include test_market.c storage_mem.c password_host.c %G%\world.c %G%\chunks.c %G%\fish.c %G%\items.c %G%\boat.c %G%\weapon.c %G%\brain.c %G%\path.c /Fe:test_market.exe
cl /nologo /std:c11 /O2 /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /I%G%\include test_boss.c storage_mem.c password_host.c %G%\world.c %G%\chunks.c %G%\fish.c %G%\items.c %G%\boat.c %G%\weapon.c %G%\brain.c %G%\path.c /Fe:test_boss.exe
cl /nologo /std:c11 /O2 /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /I%G%\include test_mobs.c storage_mem.c password_host.c %G%\world.c %G%\chunks.c %G%\fish.c %G%\items.c %G%\boat.c %G%\weapon.c %G%\brain.c %G%\path.c /Fe:test_mobs.exe
cl /nologo /std:c11 /O2 /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /I%G%\include test_steer.c storage_mem.c password_host.c %G%\world.c %G%\chunks.c %G%\fish.c %G%\items.c %G%\boat.c %G%\weapon.c %G%\brain.c %G%\path.c /Fe:test_steer.exe
cl /nologo /std:c11 /O2 /W3 /utf-8 /D_CRT_SECURE_NO_WARNINGS /I%G%\include test_pirates.c storage_mem.c password_host.c %G%\world.c %G%\chunks.c %G%\fish.c %G%\items.c %G%\boat.c %G%\weapon.c %G%\brain.c %G%\path.c /Fe:test_pirates.exe
popd
