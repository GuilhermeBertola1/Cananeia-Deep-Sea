// Onde os perfis ficam salvos. Cada plataforma implementa:
// ESP32 -> NVS (server/main/storage_nvs.c), PC -> arquivo (server/host/storage_file.c).
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "fish.h"
#include "password.h"
#include "items.h"
#include "protocol.h"

#define MAX_PROFILES 256
#define BAG_SIZE 12
// Slots do barco: 0 arma, 1 ferramenta de pesca, 2 a 4 boosts.
#define EQUIP_SLOTS 5
#define EQUIP_WEAPON 0
#define EQUIP_TOOL 1
#define EQUIP_BOOST 2

#define LOOT_SLOTS 4

typedef enum { LOOT_NONE = 0, LOOT_BAG, LOOT_CROWN } loot_kind_t;

typedef struct {
    uint8_t kind;              // loot_kind_t
    uint8_t owner;             // índice do perfil de quem morreu
    uint16_t fish[FISH_COUNT]; // só a bag tem peixes
} loot_t;

typedef struct {
    char name[NAME_MAX_LEN + 1];
    uint8_t used;
    uint32_t money; // em centavos
    uint16_t hold[FISH_COUNT];
    uint16_t x, y; // onde parou (0, 0 = nascer no porto)
    uint8_t salt[PASSWORD_SALT_LEN];      // aleatório, um por perfil
    uint8_t pass_hash[PASSWORD_HASH_LEN]; // PBKDF2(senha, sal): a senha mesmo nunca é guardada
    item_t bag[BAG_SIZE];
    uint8_t equipped[EQUIP_SLOTS];
    uint8_t boat[3];
    uint16_t damage;
    loot_t loot[LOOT_SLOTS];
    uint16_t kills, deaths;
    uint8_t enchant[BAG_SIZE]; // nível do encanto da sereia de cada item da bolsa (0 a 3)
    uint8_t has_mission;       // a sereia pediu a coroa de alguém
    uint8_t mission_target;    // índice do perfil do alvo
    uint8_t map_version;       // MAP_VERSION do mapa em que x, y foram salvos (0 = mapa antigo)
    uint16_t waypoint[WAYPOINT_COUNT][2]; // x, y de cada waypoint; (0, 0) = vazio
    int16_t reputation;        // quadro de favores: +1 por favor cumprido, -1 por favor largado
    uint16_t favors_done;      // quantos favores já cumpriu
    uint32_t escrow;           // recompensa do favor que pediu, guardada em garantia (centavos)
} profile_t;

#define PROFILE_V03_SIZE 200
#define PROFILE_V04_SIZE 204
#define PROFILE_V05_SIZE 288
// v1.2 tinha 336 bytes: os waypoints acabam no 334 e os 2 últimos eram
// sobra de alinhamento. A reputação nova cai justo nessa sobra, então o
// upgrade zera a partir dela (e não a partir do 336).
#define PROFILE_V12_SIZE 336

static inline void profile_upgrade(profile_t *p, size_t old_size) {
    size_t keep = old_size == PROFILE_V03_SIZE   ? offsetof(profile_t, boat)
                  : old_size == PROFILE_V04_SIZE ? offsetof(profile_t, loot)
                  : old_size == PROFILE_V05_SIZE ? offsetof(profile_t, enchant)
                  : old_size == PROFILE_V12_SIZE ? offsetof(profile_t, reputation)
                                                 : old_size;
    memset((uint8_t *)p + keep, 0, sizeof(profile_t) - keep);
}

// Carrega todos os perfis salvos em `out` (zerado antes). Devolve quantos achou.
int storage_load_all(profile_t *out, int max);
void storage_save(int index, const profile_t *p);
