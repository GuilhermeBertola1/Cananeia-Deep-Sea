// Núcleo do jogo, igual no ESP32 e no servidor de teste do PC.
// O servidor é a autoridade: o cliente só manda intenções (direção, vender)
// e o jogo decide posição, pesca, dinheiro e ranking.
//
// Nada aqui é thread-safe: quem chama (transporte) garante uma chamada por vez.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "fish.h"

// Os 8 primeiros slots são de gente (o transporte só usa esses); o resto é
// dos pescadores NPC, que são barcos de verdade, mas sem conexão.
#define HUMAN_SLOTS 8
#define MAX_PLAYERS 72 // 8 pessoas + até 64 NPCs (os do porto e 6 por vila perto de gente)
#define NPC_MAX (MAX_PLAYERS - HUMAN_SLOTS)
#define TICK_HZ 10
#define VIEW_RADIUS 50

// Como o jogo manda bytes para um jogador. O transporte implementa.
typedef void (*game_send_fn)(int slot, const uint8_t *data, size_t len);

// O mapa é gerado aos poucos, em chunks (chunks.h), conforme os barcos andam.
void game_init(uint32_t seed, uint32_t random_seed, game_send_fn send);

int game_connect(void);         // reserva um slot para uma conexão nova; -1 se lotado
void game_disconnect(int slot); // salva o perfil e libera o slot
void game_receive(int slot, const uint8_t *data, size_t len);
void game_tick(void);           // chamar TICK_HZ vezes por segundo
void game_save_all(void);
int game_online(void);          // quantas pessoas estão jogando agora (para o /status)
int game_add_npcs(int n);       // põe até n pescadores NPC no porto; devolve quantos entraram
void game_adaptive_market(int on); // procura dos balcões pelo que recebem (1, o padrão) ou por sorteio (0, a v1.2)
void game_village_npcs(int n);  // quantos NPCs moram em cada vila perto de gente (0 = nenhum, o padrão)
size_t game_chunks(void);       // quantos chunks do mapa estão na memória (para o /status)
// O que cada agente está pensando agora (rota /agentes), em JSON: os
// pescadores NPC, os piratas e os bosses, com as médias de cada cérebro.
// Escreve no máximo `cap` bytes (com o 0 do fim) e devolve quantos escreveu.
size_t game_agents_json(char *buf, size_t cap);

// Estratégias dos pescadores NPC: os "braços" do cérebro (brain.h).
// "Casa" é o porto ou a vila onde o NPC mora.
enum { NPC_NEAR_HOME = 0, NPC_SCHOOL, NPC_FULL_STOCK, NPC_VILLAGE, NPC_STRATEGIES };
// Como o pirata escolhe a presa (os braços do cérebro dos piratas): o barco
// mais rico (dinheiro + porão), o mais fraco (menos vida) ou o mais sozinho
// (mais longe de outro barco que possa ajudar).
enum { PIRATE_RICH = 0, PIRATE_WEAK, PIRATE_ALONE, PIRATE_ARMS };

// Retrato do mundo para a simulação sem rede (server/host/sim.c) e, mais
// tarde, para os agentes. Só lê: não muda nada no jogo.
typedef struct {
    uint32_t tick;
    int online;            // pessoas jogando (sem os NPCs)
    uint64_t money;        // dinheiro somado delas, em centavos
    uint32_t hold;         // peixes nos porões delas
    uint32_t sold;         // peixes vendidos desde o game_init
    uint64_t earned;       // quanto essas vendas pagaram, em centavos
    int schools;           // cardumes vivos
    int predators;         // tubarões (e navio fantasma) vivos
    int villages;          // vilas já descobertas
    int stock_regions;     // regiões pescadas que ainda não encheram
    size_t chunks;         // chunks do mapa na memória
    uint32_t price_port[FISH_COUNT]; // preço de cada espécie no porto, em centavos
    uint32_t price_avg[FISH_COUNT];  // média de todos os balcões, em centavos
    uint8_t demand_port[FISH_COUNT]; // procura de cada espécie no porto, em %
    uint8_t demand_min[FISH_COUNT];  // a menor e a maior procura entre todos os balcões
    uint8_t demand_max[FISH_COUNT];
    uint32_t demand_gap_near;        // diferença média de procura aprendida entre balcões vizinhos (décimos de %)
    uint32_t demand_gap_far;         // e entre balcões longe (a 512 células ou mais)
    // Pescadores NPC
    int npcs;
    int npcs_village;                // quantos deles moram numa vila (o resto mora no porto)
    uint32_t npc_left;               // NPCs de vila que foram embora (ninguém por perto)
    uint64_t npc_money;              // dinheiro somado, em centavos
    uint32_t npc_trips, npc_deaths;  // viagens terminadas (venderam) e mortes
    uint32_t npc_tows;               // vezes que encalharam e foram rebocados
    int npc_using[NPC_STRATEGIES];   // quantos estão usando cada estratégia agora
    int npc_best[NPC_STRATEGIES];    // quantos acham cada uma a melhor (maior média)
    // Quadro de favores
    uint32_t favors_posted, favors_done, favors_by_npc, favors_expired;
    // Piratas
    int pirates;                       // no mar agora
    uint32_t pirate_hunts;             // caçadas terminadas
    uint32_t pirate_kills;             // barcos que eles afundaram
    uint32_t pirates_sunk;             // piratas afundados
    int pirate_best;                   // o jeito de escolher presa que o cérebro acha melhor (PIRATE_RICH...)
    int32_t pirate_value[PIRATE_ARMS]; // a média de cada um, em centavos por caçada
} game_stats_t;

void game_stats(game_stats_t *out);
