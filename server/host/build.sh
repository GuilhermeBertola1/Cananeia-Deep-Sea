#!/bin/sh
# Compila o servidor de teste, os robôs e a simulação no Linux/macOS: ./build.sh && ./cananeia-host
cd "$(dirname "$0")"
G=../components/game
cc -std=c11 -O2 -Wall -Wextra -D_POSIX_C_SOURCE=200809L -I$G/include \
   main.c storage_file.c password_host.c $G/world.c $G/chunks.c $G/fish.c $G/items.c $G/boat.c $G/weapon.c $G/brain.c $G/path.c $G/game.c -o cananeia-host
cc -std=c11 -O2 -Wall -Wextra -D_POSIX_C_SOURCE=200809L -I$G/include bots.c -o bots
cc -std=c11 -O2 -Wall -Wextra -D_POSIX_C_SOURCE=200809L -I$G/include \
   sim.c storage_mem.c password_host.c $G/world.c $G/chunks.c $G/fish.c $G/items.c $G/boat.c $G/weapon.c $G/brain.c $G/path.c $G/game.c -o sim
cc -std=c11 -O2 -Wall -Wextra -I$G/include mapa.c $G/world.c -o mapa
cc -std=c11 -O2 -Wall -Wextra -I$G/include test_mapa.c $G/world.c -o test_mapa
cc -std=c11 -O2 -Wall -Wextra -I$G/include test_brain.c $G/brain.c -o test_brain
# O test_favors, o test_market, o test_boss, o test_mobs, o test_steer e o test_pirates incluem o game.c inteiro (para mexer no estado por dentro): não passe o game.c de novo.
cc -std=c11 -O2 -Wall -Wextra -D_POSIX_C_SOURCE=200809L -I$G/include test_favors.c storage_mem.c password_host.c \
   $G/world.c $G/chunks.c $G/fish.c $G/items.c $G/boat.c $G/weapon.c $G/brain.c $G/path.c -o test_favors
cc -std=c11 -O2 -Wall -Wextra -D_POSIX_C_SOURCE=200809L -I$G/include test_market.c storage_mem.c password_host.c \
   $G/world.c $G/chunks.c $G/fish.c $G/items.c $G/boat.c $G/weapon.c $G/brain.c $G/path.c -o test_market
cc -std=c11 -O2 -Wall -Wextra -D_POSIX_C_SOURCE=200809L -I$G/include test_boss.c storage_mem.c password_host.c \
   $G/world.c $G/chunks.c $G/fish.c $G/items.c $G/boat.c $G/weapon.c $G/brain.c $G/path.c -o test_boss
cc -std=c11 -O2 -Wall -Wextra -D_POSIX_C_SOURCE=200809L -I$G/include test_mobs.c storage_mem.c password_host.c \
   $G/world.c $G/chunks.c $G/fish.c $G/items.c $G/boat.c $G/weapon.c $G/brain.c $G/path.c -o test_mobs
cc -std=c11 -O2 -Wall -Wextra -D_POSIX_C_SOURCE=200809L -I$G/include test_steer.c storage_mem.c password_host.c \
   $G/world.c $G/chunks.c $G/fish.c $G/items.c $G/boat.c $G/weapon.c $G/brain.c $G/path.c -o test_steer
cc -std=c11 -O2 -Wall -Wextra -D_POSIX_C_SOURCE=200809L -I$G/include test_pirates.c storage_mem.c password_host.c \
   $G/world.c $G/chunks.c $G/fish.c $G/items.c $G/boat.c $G/weapon.c $G/brain.c $G/path.c -o test_pirates
