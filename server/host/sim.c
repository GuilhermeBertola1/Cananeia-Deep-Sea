// Simulação sem rede: o núcleo do jogo (game.c) roda direto, sem WebSocket e
// sem esperar o relógio. Uma hora de jogo passa em segundos.
//
// Dois tipos de barco no mar:
//   - capitães de teste, iguais aos robôs do bots.c: fazem papel de gente e
//     falam com o jogo pelas mesmas mensagens do cliente (C_JOIN, C_INPUT,
//     C_SELL), só que chamando game_receive() em vez de mandar pela rede;
//   - pescadores NPC, que moram dentro do jogo (game_add_npcs) e aprendem
//     qual estratégia rende mais com o cérebro (brain.c).
//
// A cada minuto de jogo sai uma linha no CSV com a economia (dinheiro, peixes
// vendidos, preços no porto e a média dos balcões) e o que os NPCs estão
// fazendo. Mesma semente = mesmo resultado, sempre: é isso que deixa comparar
// uma mudança com a outra.
//
// Uso: sim [capitães] [minutos] [semente] [arquivo.csv] [npcs do porto] [npcs por vila] [favores] [procura]
//   sim                       -> 8 capitães, 60 min, semente 1337, sim.csv, 8 NPCs no porto, 6 por vila
//   sim 4 240 42 a.csv 16     -> 4 capitães, 4 horas, semente 42, 16 NPCs no porto
//   sim 8 60 1337 b.csv 0 0   -> sem NPC nenhum (igual ao passo 1)
//   sim 8 240 1337 c.csv 8 6 1 -> e os capitães pedem entregas no quadro de favores
//   sim 8 240 1337 d.csv 8 6 0 0 -> procura dos balcões por sorteio, como na v1.2 (1 = adaptativa, o padrão)
//   sim 8 60 1337 e.csv 8 6 0 1 250 -> os capitães pescam a até 250 células do cais (o padrão é 80)
// Perto do porto (o padrão), só as vilas a até 300 células ganham NPCs, e não
// aparece pirata (eles nascem a 120 células ou mais). Mais longe, os capitães
// encontram jacaré, barracuda, orca e piratas: no fim sai quem afundou eles.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "game.h"
#include "protocol.h"

#define PASSWORD "capitao123"
static int wander_range = 80; // o capitão pesca a até 80 células do cais (o 9º argumento muda)
#define FULL_PCT 80     // com o porão 80% cheio, volta para vender

typedef enum { GO_FISH = 0, GO_HOME } plan_t;

typedef struct {
    int slot;     // -1 = não entrou
    int playing;  // recebeu S_WELCOME
    int x, y;
    uint32_t money;
    int capacity, hold, hp, hp_max;
    uint8_t flags;
    plan_t plan;
    int8_t dx, dy;          // rumo que está mandando
    uint32_t next_think;    // tick da próxima decisão
    uint32_t detour_until;  // voltando: desvia até este tick (bateu na costa)
    int last_x, last_y;     // onde estava na última decisão
} captain_t;

static captain_t caps[HUMAN_SLOTS];
static int n_caps = 8;
static int by_slot[MAX_PLAYERS]; // slot -> capitão (-1 = não é capitão)
static const char *STRATEGY[NPC_STRATEGIES] = {"casa", "cardume", "estoque", "vila"};
static unsigned errors;
static int favors; // 1 = os capitães pedem entregas no quadro de favores
static uint32_t tick; // nosso relógio: o jogo não usa o relógio de verdade

// O que aconteceu com os capitães (passo 12), pelos S_EVENT que eles recebem.
static uint8_t is_pirate_id[MAX_PLAYERS]; // pelo S_PLAYER (tipo 2 = pirata)
static struct {
    unsigned deaths_pirate, deaths_pred[PRED_KINDS], deaths_boss, deaths_other;
    unsigned bites[PRED_KINDS]; // mordidas, queimaduras e botes, por bicho
    unsigned stolen;            // peixes que as barracudas roubaram
} hits;
static const char *PRED_NAME[PRED_KINDS] = {"tubarão", "navio fantasma", "boto", "água-viva", "barracuda", "jacaré", "orca"};

static uint32_t rng;
static uint32_t rnd(void) {
    rng ^= rng << 13, rng ^= rng >> 17, rng ^= rng << 5;
    return rng;
}

static int sign(int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

// --- o que o jogo "manda pela rede" ------------------------------------------

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// O jogo chama isto em vez de mandar bytes pelo WebSocket. O capitão só
// precisa do S_STATE (onde está, porão, vida) e de saber se deu erro.
static void on_send(int slot, const uint8_t *m, size_t len) {
    if (slot < 0 || slot >= MAX_PLAYERS || by_slot[slot] < 0 || len < 1) return;
    captain_t *c = &caps[by_slot[slot]];
    switch (m[0]) {
    case S_WELCOME:
        c->playing = 1;
        break;
    case S_ERROR:
        errors++;
        fprintf(stderr, "capitão %d recebeu S_ERROR %d\n", by_slot[slot] + 1, len > 1 ? m[1] : -1);
        break;
    case S_PLAYER: // u8 id, u8 cor, u8 tipo, ...
        if (len >= 4 && m[1] < MAX_PLAYERS) is_pirate_id[m[1]] = m[3] == 2;
        break;
    case S_EVENT: // u8 tipo, u8 espécie, u16 qtd, u32 valor
        if (len < 3) break;
        if (m[1] == EV_DIED) {
            uint8_t k = m[2];
            if (k < MAX_PLAYERS && is_pirate_id[k]) hits.deaths_pirate++;
            else if (k >= KILLER_BOSS) hits.deaths_boss++;
            else if (k >= KILLER_PREDATOR && k - KILLER_PREDATOR < PRED_KINDS) hits.deaths_pred[k - KILLER_PREDATOR]++;
            else hits.deaths_other++;
        } else if (m[1] == EV_BITTEN && m[2] < PRED_KINDS) {
            hits.bites[m[2]]++;
        } else if (m[1] == EV_FISH_STOLEN) {
            hits.stolen++;
        }
        break;
    case S_STATE:
        // u8 op, u32 tick, u16 x, u16 y, u8 fração x, u8 fração y, u16 proa, u16 velocidade
        // (os 6 bytes desde a v16), u32 dinheiro, u16 capacidade, u8 speed, u8 vel, u8 flags,
        // u16 vida, u16 vida máx, u8 recarga, u16 porão[FISH_COUNT]
        if (len < 29 + 2 * FISH_COUNT) return;
        c->x = u16(m + 5), c->y = u16(m + 7);
        c->money = u32(m + 15);
        c->capacity = u16(m + 19);
        c->flags = m[23];
        c->hp = u16(m + 24), c->hp_max = u16(m + 26);
        c->hold = 0;
        for (int i = 0; i < FISH_COUNT; i++) c->hold += u16(m + 29 + 2 * i);
        break;
    }
}

// --- o capitão ----------------------------------------------------------------

static void send_msg(captain_t *c, const uint8_t *m, size_t len) { game_receive(c->slot, m, len); }

static void steer(captain_t *c, int dx, int dy) {
    if (dx == c->dx && dy == c->dy) return; // o cliente também só manda quando muda
    c->dx = (int8_t)dx, c->dy = (int8_t)dy;
    uint8_t m[3] = {C_INPUT, (uint8_t)c->dx, (uint8_t)c->dy};
    send_msg(c, m, 3);
}

static void random_heading(captain_t *c) {
    int dx, dy;
    do dx = (int)(rnd() % 3) - 1, dy = (int)(rnd() % 3) - 1;
    while (!dx && !dy);
    steer(c, dx, dy);
}

static void join(int i) {
    captain_t *c = &caps[i];
    c->slot = game_connect();
    if (c->slot < 0) return;
    by_slot[c->slot] = i;
    char name[24];
    snprintf(name, sizeof name, "capitao%d", i + 1);
    uint8_t m[64];
    size_t nl = strlen(name), pl = strlen(PASSWORD), p = 0;
    m[p++] = C_JOIN;
    m[p++] = PROTOCOL_VERSION;
    m[p++] = (uint8_t)nl;
    memcpy(m + p, name, nl), p += nl;
    m[p++] = (uint8_t)pl;
    memcpy(m + p, PASSWORD, pl), p += pl;
    send_msg(c, m, p);
}

// Decide uma vez por segundo, mais ou menos (como um jogador apertando teclas).
static void think(captain_t *c) {
    if (!c->playing || tick < c->next_think) return;
    c->next_think = tick + TICK_HZ / 2 + rnd() % TICK_HZ;
    int stuck = c->x == c->last_x && c->y == c->last_y;
    c->last_x = c->x, c->last_y = c->y;

    if (c->flags & STATE_AT_DOCK) {
        // No cais: vende tudo, conserta e sai de novo.
        if (c->hold) {
            uint8_t m[2] = {C_SELL, FISH_NONE};
            send_msg(c, m, 2);
        }
        if (c->hp < c->hp_max) {
            uint8_t m[1] = {C_REPAIR};
            send_msg(c, m, 1);
        }
        // Metade das vezes que passa no cais pede 5 peixes das espécies 0, 1 ou 2 por $15
        // (com um pedido já aberto, o jogo recusa: tudo bem).
        if (favors && rnd() % 2 == 0) {
            uint32_t reward = 1500;
            uint8_t m[8] = {C_FAVOR_POST, FAVOR_DELIVERY, (uint8_t)(rnd() % 3), 5,
                            (uint8_t)reward, (uint8_t)(reward >> 8), 0, 0};
            send_msg(c, m, 8);
        }
        c->plan = GO_FISH;
    }

    if (c->plan == GO_FISH) {
        if (c->capacity && c->hold * 100 >= c->capacity * FULL_PCT) {
            c->plan = GO_HOME;
        } else {
            // Pesca andando (a pesca passiva só acontece com o barco andando).
            // Longe demais do cais, vira para ele; senão muda de rumo às vezes.
            int far = abs(c->x - DOCK_X) > wander_range || abs(c->y - DOCK_Y) > wander_range;
            if (far) steer(c, sign(DOCK_X - c->x), sign(DOCK_Y - c->y));
            else if (stuck || rnd() % 6 == 0) random_heading(c);
            return;
        }
    }

    // Voltando: aponta para o cais. Se bateu na costa, desvia por uns segundos
    // para um lado qualquer e tenta de novo (o pescador NPC do passo 3 vai
    // achar o caminho de verdade).
    if (tick < c->detour_until) {
        if (stuck) random_heading(c);
        return;
    }
    if (stuck && (c->dx || c->dy)) {
        random_heading(c);
        c->detour_until = tick + (2 + rnd() % 4) * TICK_HZ;
        return;
    }
    steer(c, sign(DOCK_X - c->x), sign(DOCK_Y - c->y));
}

// --- relatório ------------------------------------------------------------------

static void csv_header(FILE *f) {
    fprintf(f, "minuto,online,dinheiro,porao,vendidos,ganho,cardumes,predadores,vilas,regioes_pescadas,chunks");
    for (int sp = 0; sp < FISH_COUNT; sp++) fprintf(f, ",porto_%s", SPECIES[sp].name);
    for (int sp = 0; sp < FISH_COUNT; sp++) fprintf(f, ",media_%s", SPECIES[sp].name);
    fprintf(f, ",npcs,npcs_vila,npc_dinheiro,npc_viagens,npc_mortes,npc_reboques,npc_foram_embora");
    for (int i = 0; i < NPC_STRATEGIES; i++) fprintf(f, ",usando_%s", STRATEGY[i]);
    for (int i = 0; i < NPC_STRATEGIES; i++) fprintf(f, ",melhor_%s", STRATEGY[i]);
    for (int sp = 0; sp < FISH_COUNT; sp++) fprintf(f, ",procura_porto_%s", SPECIES[sp].name);
    for (int sp = 0; sp < FISH_COUNT; sp++) fprintf(f, ",procura_min_%s,procura_max_%s", SPECIES[sp].name, SPECIES[sp].name);
    fprintf(f, ",diferenca_vizinhos,diferenca_longe");
    fprintf(f, ",piratas,pirata_cacadas,pirata_afundaram,piratas_afundados,pirata_melhor");
    fprintf(f, ",pirata_media_rico,pirata_media_fraco,pirata_media_sozinho\n");
}

// Dinheiro em reais com 2 casas, para abrir direto numa planilha.
static void csv_row(FILE *f, int minute, const game_stats_t *s) {
    fprintf(f, "%d,%d,%.2f,%u,%u,%.2f,%d,%d,%d,%d,%zu", minute, s->online, s->money / 100.0, s->hold, s->sold,
            s->earned / 100.0, s->schools, s->predators, s->villages, s->stock_regions, s->chunks);
    for (int sp = 0; sp < FISH_COUNT; sp++) fprintf(f, ",%.2f", s->price_port[sp] / 100.0);
    for (int sp = 0; sp < FISH_COUNT; sp++) fprintf(f, ",%.2f", s->price_avg[sp] / 100.0);
    fprintf(f, ",%d,%d,%.2f,%u,%u,%u,%u", s->npcs, s->npcs_village, s->npc_money / 100.0, s->npc_trips, s->npc_deaths,
            s->npc_tows, s->npc_left);
    for (int i = 0; i < NPC_STRATEGIES; i++) fprintf(f, ",%d", s->npc_using[i]);
    for (int i = 0; i < NPC_STRATEGIES; i++) fprintf(f, ",%d", s->npc_best[i]);
    for (int sp = 0; sp < FISH_COUNT; sp++) fprintf(f, ",%d", s->demand_port[sp]);
    for (int sp = 0; sp < FISH_COUNT; sp++) fprintf(f, ",%d,%d", s->demand_min[sp], s->demand_max[sp]);
    fprintf(f, ",%.1f,%.1f", s->demand_gap_near / 10.0, s->demand_gap_far / 10.0);
    // pirata_melhor: 0 rico, 1 fraco, 2 sozinho. As médias em reais por caçada.
    fprintf(f, ",%d,%u,%u,%u,%d", s->pirates, s->pirate_hunts, s->pirate_kills, s->pirates_sunk, s->pirate_best);
    for (int k = 0; k < PIRATE_ARMS; k++) fprintf(f, ",%.2f", s->pirate_value[k] / 100.0);
    fprintf(f, "\n");
}

int main(int argc, char **argv) {
    if (argc > 1) n_caps = atoi(argv[1]);
    int minutes = argc > 2 ? atoi(argv[2]) : 60;
    uint32_t seed = argc > 3 ? (uint32_t)strtoul(argv[3], NULL, 10) : 1337;
    const char *path = argc > 4 ? argv[4] : "sim.csv";
    int n_npcs = argc > 5 ? atoi(argv[5]) : 8;
    int per_village = argc > 6 ? atoi(argv[6]) : 6;
    favors = argc > 7 ? atoi(argv[7]) : 0;
    int adaptive = argc > 8 ? atoi(argv[8]) : 1;
    if (argc > 9) wander_range = atoi(argv[9]);
    if (n_caps < 0) n_caps = 0;
    if (n_caps > HUMAN_SLOTS) n_caps = HUMAN_SLOTS;
    if (minutes < 1) minutes = 1;

    FILE *f = fopen(path, "w");
    if (!f) { fprintf(stderr, "não consegui criar %s\n", path); return 1; }

    // Tudo sai da semente: o mapa e os sorteios do jogo e dos capitães.
    rng = seed * 2654435761u | 1;
    game_init(seed, seed * 2246822519u + 1, on_send);
    for (int i = 0; i < MAX_PLAYERS; i++) by_slot[i] = -1;
    for (int i = 0; i < n_caps; i++) join(i);
    n_npcs = game_add_npcs(n_npcs);
    game_village_npcs(per_village);
    game_adaptive_market(adaptive);

    printf("%d capitães, %d NPCs no porto e %d por vila, %d min de jogo, semente %u -> %s\n", n_caps, n_npcs,
           per_village, minutes, seed, path);
    csv_header(f);
    clock_t start = clock();
    uint32_t end = (uint32_t)minutes * 60 * TICK_HZ;
    game_stats_t s;
    for (tick = 1; tick <= end; tick++) {
        for (int i = 0; i < n_caps; i++) think(&caps[i]);
        game_tick();
        if (tick % (60 * TICK_HZ) == 0) {
            game_stats(&s);
            csv_row(f, (int)(tick / (60 * TICK_HZ)), &s);
            if (tick % (10 * 60 * TICK_HZ) == 0)
                printf("[%3u min] capitães $%.2f | NPCs $%.2f, %u viagens, %u mortes, usando %d/%d/%d/%d | vendidos %u\n",
                       tick / (60 * TICK_HZ), s.money / 100.0, s.npc_money / 100.0, s.npc_trips, s.npc_deaths,
                       s.npc_using[0], s.npc_using[1], s.npc_using[2], s.npc_using[3], s.sold);
        }
    }
    fclose(f);

    double secs = (double)(clock() - start) / CLOCKS_PER_SEC;
    if (secs < 0.001) secs = 0.001;
    game_stats(&s);
    printf("\nFim: %d/%d capitães jogando, %u peixes vendidos por $%.2f, %u erros\n", s.online, n_caps, s.sold,
           s.earned / 100.0, errors);
    if (s.npcs) {
        printf("NPCs: %d no mar (%d de vila), $%.2f no total, %u viagens, %u mortes, %u reboques. Acham melhor:",
               s.npcs, s.npcs_village, s.npc_money / 100.0, s.npc_trips, s.npc_deaths, s.npc_tows);
        for (int i = 0; i < NPC_STRATEGIES; i++) printf(" %s %d", STRATEGY[i], s.npc_best[i]);
        printf("\n");
    }
    if (s.favors_posted)
        printf("Favores: %u pedidos, %u cumpridos (%u por NPCs), %u venceram o prazo\n", s.favors_posted,
               s.favors_done, s.favors_by_npc, s.favors_expired);
    unsigned deaths = hits.deaths_pirate + hits.deaths_boss + hits.deaths_other;
    for (int k = 0; k < PRED_KINDS; k++) deaths += hits.deaths_pred[k];
    printf("Capitães afundados: %u (piratas %u, bosses %u, outros %u", deaths, hits.deaths_pirate, hits.deaths_boss,
           hits.deaths_other);
    for (int k = 0; k < PRED_KINDS; k++)
        if (hits.deaths_pred[k]) printf(", %s %u", PRED_NAME[k], hits.deaths_pred[k]);
    printf(")\nAtaques de bichos nos capitães:");
    for (int k = 0; k < PRED_KINDS; k++)
        if (hits.bites[k]) printf(" %s %u", PRED_NAME[k], hits.bites[k]);
    printf(" | peixes roubados por barracuda: %u\n", hits.stolen);
    if (s.pirate_hunts || s.pirates)
        printf("Piratas: %u caçadas, afundaram %u barcos, %u afundados. Médias: rico $%.2f, fraco $%.2f, sozinho $%.2f\n",
               s.pirate_hunts, s.pirate_kills, s.pirates_sunk, s.pirate_value[0] / 100.0, s.pirate_value[1] / 100.0,
               s.pirate_value[2] / 100.0);
    printf("%d min de jogo em %.1f s (%.0fx mais rápido que o real)\n", minutes, secs, minutes * 60.0 / secs);
    return errors ? 1 : 0;
}
