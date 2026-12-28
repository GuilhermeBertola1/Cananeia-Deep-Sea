#include "game.h"
#include "world.h"
#include "chunks.h"
#include "fish.h"
#include "protocol.h"
#include "storage.h"
#include "items.h"
#include "password.h"
#include "boat.h"
#include "weapon.h"
#include "brain.h"
#include "path.h"
#include <stdarg.h>
#include <stdio.h>

#define MAX_SCHOOLS 288 // até 36 por barco (no Recife), com 8 barcos espalhados
#define PASSIVE_CATCH_PCT 6 // chance por tick em movimento
#define SCHOOL_CATCH_PCT 35 // chance por tick dentro do cardume
#define BASE_SPEED 5 // células por segundo
#define MAX_SPEED 16
#define BASE_HP 100
#define CRASH_MIN_SPEED 4
#define CRASH_DAMAGE 2
#define BROKEN_SPEED 2
#define CHEST_PER_MILLE 4
#define SAVE_EVERY (30 * TICK_HZ)
#define RANK_SIZE 10
#define MAX_SHOTS 64
#define MAX_DROPS 32
#define DROP_LIFE (5 * 60 * TICK_HZ) // bag e coroa somem do mar em 5 minutos
// Posição do tiro em 1/256 de célula, para andar em qualquer ângulo só com inteiros.
#define SUB 256
#define CROWN_BOUNTY_CENTS 2500 // o mercenário paga $25 por coroa
// A sereia mora numa pedra no meio do Recife (ver "estruturas").
#define MERMAID_REACH 3   // até quantas células dá para falar com ela
#define MERMAID_SAFE_R 8  // zona segura em volta da pedra
#define SPIN_COOLDOWN (60 * TICK_HZ) // uma volta na roleta por minuto
#define STEAL_PCT 10
#define STEAL_MAX_CENTS 10000 // ela rouba 10% do dinheiro, no máximo $100
// Vilas de pescadores na costa das ilhas do Mangue e do Arquipélago: vendem e
// consertam, e cada uma paga mais por uma espécie (ver "estruturas").
#define VILLAGE_SAFE_R 10
#define VILLAGE_BONUS_PCT 25  // a mais pela espécie preferida

// Forte do armeiro: numa ilha perto do porto, mas fora da zona segura dele,
// para o jogador sair do porto para comprar a primeira arma.
#define ARMORY_MIN_DIST 40   // do porto
#define ARMORY_MAX_DIST 90
#define ARMORY_SPACING 30    // das vilas e das pedras da sereia
#define ARMORY_SAFE_R 8

// Mascate: em cada vila, ao lado do lojista. Vende itens épicos já
// encantados, uma unidade de cada; o catálogo de todas as vilas troca junto.
#define PEDDLER_ITEMS 2
#define CATALOG_TIME (30 * 60 * TICK_HZ)
#define PEDDLER_PRICE 4000000         // $40.000 por um épico
#define PEDDLER_ENCHANT_PRICE 1500000 // mais $15.000 por nível de encanto
// Encomenda do mascate: uns $300 em peixe (pelo preço cheio), de 5 a 50
// peixes. Paga o dobro do preço do mercado na hora da entrega, mais um baú.
#define QUEST_VALUE 30000
#define QUEST_MIN 5
#define QUEST_MAX 50
#define QUEST_PAY_PCT 200
#define QUEST_FRESH_PCT 80 // só pede espécie que está a 80% ou mais do preço cheio

// Tubarões: rondam o mar fundo e caçam barcos fracos. Não entram no raso
// nem nas zonas seguras, então a costa é um refúgio.
#define MAX_PREDATORS 400 // por barco: uns 45 no Recife (tubarões, 2 manchas de água-viva e 3 cardumes de barracuda); 8 barcos, mais o navio fantasma
#define PRED_SEND_MAX 40  // no S_STATE vão no máximo 40 bichos, para a mensagem caber em `out`
#define SHARK_RESPAWN (15 * TICK_HZ) // a cada 15 s, um tubarão novo em cada barco que tiver menos
#define SHARK_HP 40
#define SHARK_BITE 8              // dano de cada mordida
#define SHARK_BITE_EVERY 15       // ticks entre mordidas (1,5 s)
#define SHARK_SENSE 15            // de quantas células ele sente a presa
// Barco com menos de 75% da vida é presa. Até o passo 12 era "menos de 120 de
// vida", e o barco de fábrica (100) era presa desde que saía do porto: no sim,
// os tubarões afundavam uns 5 capitães por hora perto do porto. Com 75%, as
// mortes por tubarão caíram um terço, e as dos pescadores NPC para um quarto.
#define SHARK_WEAK_PCT 75
#define SHARK_SPEED_WANDER 3      // células por segundo, passeando
#define SHARK_SPEED_CHASE 7       // e caçando: o barco de fábrica faz 5
#define SHARK_BOUNTY_CENTS 1500   // $15 por tubarão afundado
// Boto-cinza (v1.3): vive em grupo na Baía, no Mangue e no Arquipélago, e
// entra em qualquer água, até no porto. Não ataca: segue o barco mais perto,
// cerca o peixe (a pesca andando rende BOTO_CATCH_PCT) e espanta tubarão.
// Quem atira num boto fica malvisto pelos botos (eles fogem dele); quem mata
// um paga multa e perde reputação.
#define BOTO_HP 30
#define BOTO_SENSE 12             // de quantas células ele vê um barco
#define BOTO_KEEP 3               // e chega até essa distância dele
#define BOTO_HELP 6               // boto a até 6 células ajuda a pescar
#define BOTO_CATCH_PCT 150        // pesca andando +50%
#define BOTO_GUARD 6              // tubarão não caça barco com boto a até 6 células
#define BOTO_SPEED 6              // células por segundo
#define BOTO_FLEE (5 * TICK_HZ)   // levou tiro: foge por 5 s
#define BOTO_GRUDGE (10 * 60 * TICK_HZ) // e os botos evitam o atirador por 10 min
#define BOTO_FINE_CENTS 10000     // matar um boto: $100 de multa
#define BOTO_FINE_REP 2           // e -2 de reputação
// Água-viva: em manchas de 6 a 10 no Arquipélago, no Mar aberto, no Recife
// e no Abismo. Não caça: boia devagar (com o vento, dentro da tempestade) e
// some depois de uns minutos. Quem encosta leva queimadura e fica lento.
#define JELLY_HP 5
#define JELLY_STING 3                   // dano da queimadura
#define JELLY_STING_EVERY TICK_HZ       // cada água-viva queima no máximo 1 vez por segundo
#define JELLY_SLOW 2                    // encostado numa, o barco anda no máximo 2 células/s
#define JELLY_DRIFT_EVERY (3 * TICK_HZ) // boia 1 célula a cada 3 s
#define JELLY_LIFE (4 * 60 * TICK_HZ)   // a mancha dura 4 a 5 min
#define JELLY_BLOOM_MIN 6
#define JELLY_BLOOM_MAX 10
#define JELLY_BLOOM_R 4                 // raio da mancha
// Barracuda (passo 8): cardumes de 4 a 6 no Recife, no Arquipélago e no Mar
// aberto. Não quer afundar ninguém: cerca o barco que tem peixe no porão e
// rouba um peixe por vez. Depois de roubar BARRACUDA_FULL, está satisfeita e
// vai embora. No passo 12 ficou mais forte (cardume maior, mais cardumes, vê
// de mais longe e rouba mais): antes, no sim, roubava uns 3 peixes por hora.
#define BARRACUDA_HP 15
#define BARRACUDA_SENSE 18                  // de quantas células ela vê um barco com peixe
#define BARRACUDA_SPEED 9                   // células por segundo atrás do barco (o de fábrica faz 5)
#define BARRACUDA_SPEED_WANDER 4
#define BARRACUDA_STEAL_EVERY (2 * TICK_HZ) // cada uma rouba no máximo 1 peixe a cada 2 s
#define BARRACUDA_FULL 5                    // um cardume de 5 leva uns 25 peixes, se ninguém fugir
#define BARRACUDA_BOUNTY_CENTS 500          // $5
// Jacaré: espera parado no raso do Mangue. Barco a até GATOR_LUNGE_R células
// leva o bote: ele corre por até 2 s, morde forte uma vez e volta devagar
// para o lugar dele. Não sai do raso nem da água normal.
#define GATOR_HP 60
#define GATOR_LUNGE_R 3
#define GATOR_LUNGE_SPEED 12           // células por segundo no bote
#define GATOR_LUNGE_TIME (2 * TICK_HZ)
#define GATOR_BITE 15
#define GATOR_REST (8 * TICK_HZ)       // depois do bote, descansa 8 s
#define GATOR_SPEED_HOME 2
#define GATOR_BOUNTY_CENTS 2500        // $25
// Orca: no Abismo e, menos, no Mar aberto. Caça tubarão antes de barco, e
// só caça barco ferido (com menos de ORCA_PREY_PCT da vida). Quem atira nela
// vira o alvo, com qualquer vida. Com menos de ORCA_FLEE_PCT da vida, foge e
// não ataca mais.
#define ORCA_HP 120
#define ORCA_PREY_PCT 60               // balanceamento (passo 12): caçando qualquer barco, a orca afundava demais
#define ORCA_SENSE 20
#define ORCA_SPEED 8
#define ORCA_BITE 12                   // num barco
#define ORCA_SHARK_BITE 25             // num tubarão (40 de vida: duas mordidas)
#define ORCA_BITE_EVERY (2 * TICK_HZ)
#define ORCA_FLEE_PCT 40
#define ORCA_BOUNTY_CENTS 6000         // $60
// Eventos do mundo: de tempos em tempos acontece um, anunciado para todos.
#define EVENT_FIRST (2 * 60 * TICK_HZ) // o primeiro vem entre 2 e 4 min
#define EVENT_GAP (4 * 60 * TICK_HZ)   // depois, um a cada 4 a 8 min
#define EVENT_MIN_DIST 40              // longe do porto
#define STORM_R 25
#define STORM_TIME (120 * TICK_HZ)
#define STORM_DRIFT_EVERY (2 * TICK_HZ) // a tempestade anda 1 célula a cada 2 s
#define STORM_PUSH_EVERY TICK_HZ        // o vento empurra o barco 1 célula por segundo
#define STORM_HURT_EVERY (2 * TICK_HZ)  // as ondas tiram 1 de vida a cada 2 s
#define STORM_CATCH_PCT 200             // mas o peixe sobe: pesca em dobro
#define SQUID_R 20
#define SQUID_TIME (90 * TICK_HZ)
#define SQUID_SCHOOLS 6
// Navio fantasma: aparece como evento, atira em qualquer barco perto e só
// afunda com muito dano. O prêmio é dividido pelo dano que cada um deu.
#define GHOST_TIME (150 * TICK_HZ)
#define GHOST_R 30                 // área anunciada em volta do navio
#define GHOST_HP 300
#define GHOST_SENSE 20             // de quantas células ele vê um barco
#define GHOST_KEEP 6               // chega até essa distância e fica atirando
#define GHOST_SPEED 4              // células por segundo
#define GHOST_RANGE 12
#define GHOST_RELOAD (2 * TICK_HZ)
#define GHOST_DAMAGE 10
#define GHOST_SHOT_SPEED 2
#define GHOST_BOUNTY_CENTS 30000   // $300 divididos entre quem acertou

// Clima (v0.9): vale para o mapa todo e se alterna com o tempo limpo.
// Chuva: o peixe sobe e a pesca rende mais. Neblina: o servidor só conta
// onde estão os barcos e os bichos que estão a menos de FOG_VIEW células.
#define WEATHER_FIRST (3 * 60 * TICK_HZ) // o primeiro vem entre 3 e 6 min
#define WEATHER_GAP (3 * 60 * TICK_HZ)   // tempo limpo entre um e outro: 3 a 6 min
#define WEATHER_TIME (2 * 60 * TICK_HZ)  // chuva ou neblina duram 2 a 4 min
#define RAIN_CATCH_PCT 125               // chuva: pesca 25% maior
#define FOG_VIEW 16                      // neblina: só se vê até 16 células

// Poderes das armas únicas (weapon_t.fx).
#define LEECH_PCT 25          // Dente: % do dano que volta como conserto
#define GRAB_TICKS (2 * TICK_HZ) // Tentáculo: tempo que o alvo fica preso

// Bosses: um por vez, numa agenda própria (pode coincidir com tempestade e afins).
// Para testar, compile com -DBOSS_FIRST=100 (o primeiro vem em 10 s).
#ifndef BOSS_FIRST
#define BOSS_FIRST (10 * 60 * TICK_HZ) // o primeiro vem entre 10 e 20 min
#endif
#define BOSS_GAP (20 * 60 * TICK_HZ)   // depois, um a cada 20 a 40 min
#define BOSS_TIME (5 * 60 * TICK_HZ)   // tempo para afundar o boss antes que ele vá embora
#define BOSS_MIN_DIST 60               // longe do porto
#define BOSS_SENSE 25                  // de quantas células ele vê um barco
#define BOSS_HELPER_PCT 10             // quem deu 10% do dano ganha um baú

// Golpes dos bosses (v1.3): ver "bosses" mais abaixo. Tempos em ticks (10 = 1 s).
#define BOSS_APPROACH_MAX (4 * TICK_HZ) // tempo máximo chegando perto antes de avisar mesmo assim
#define BOSS_PHASE2_REST_PCT 70         // na fase 2 (menos de metade da vida) descansa 30% menos
#define BOSS_REWARD_DEALT 10            // recompensa do golpe: 10 por ponto de dano dado...
#define BOSS_REWARD_TAKEN 1             // ... menos 1 por ponto levado no mesmo tempo
#define BOSS_MAX_REPEAT 2               // nunca o mesmo golpe 3 vezes seguidas: boss previsível não tem graça

#define MEGA_SPEED 5          // células por segundo, nadando
#define MEGA_CHARGE_SPEED 12  // na investida: corre até o ponto avisado
#define MEGA_CHARGE_FROM 12   // chega a essa distância antes de avisar a investida
#define MEGA_BITE 25
#define MEGA_DIVE_DAMAGE 30   // mergulho: some e sai embaixo do círculo avisado
#define MEGA_DIVE_R 2
#define MEGA_DIVE_LOCK 8      // nos últimos 0,8 s do aviso o círculo para de seguir o barco
#define MEGA_FRENZY_SPEED 8   // frenesi (fase 2): mais rápido, morde de pouco em pouco
#define MEGA_FRENZY_BITE 12
#define MEGA_FRENZY_EVERY 15

#define KRAKEN_REACH 12              // alcance dos tentáculos: canhão (18) e mosquete (14) batem de fora
#define KRAKEN_ARMS 3                // quantos barcos ele agarra de uma vez
#define KRAKEN_DAMAGE 12
#define KRAKEN_PULL 2                // células que o tentáculo puxa o barco para perto
#define KRAKEN_DASH_LEN 10           // dash: dispara em linha reta até 10 células
#define KRAKEN_DASH_DAMAGE 20        // em cada barco que estiver no caminho
#define KRAKEN_INK_SHOTS 12          // anel de tinta: 12 jatos em volta
#define KRAKEN_INK_DAMAGE 10
#define KRAKEN_INK_RANGE 14
#define KRAKEN_INK_SPEED 2
#define KRAKEN_WHIRL_R 18            // redemoinho (fase 2): puxa quem está a até 18 células
#define KRAKEN_WHIRL_EVERY TICK_HZ   // 1 célula por segundo
#define KRAKEN_WHIRL_DAMAGE 3

#define CTHULHU_SPEED 2                // células por segundo: lento, mas vai em qualquer água
#define CTHULHU_RING_DAMAGE 12         // anel de 8 tiros, girando 22,5 graus a cada vez
#define CTHULHU_RING_RANGE 16
#define CTHULHU_RING_SPEED 2
#define CTHULHU_MADNESS_R 15           // perto dele, o leme fica invertido
#define CTHULHU_CALL_SHARKS 2          // chamado do abismo: tubarões perto do alvo
#define CTHULHU_GAZE_LEN 20            // olhar (fase 2): uma linha de 20 células
#define CTHULHU_GAZE_DAMAGE 35

// Mecânico: preço pela raridade mínima do item que sai. Nunca sai comum:
// dois comuns já dão um raro.
static const uint32_t COMBINE_PRICE[RARITY_COUNT] = {0, 8000, 25000, 60000};

// Mercado: cada balcão (o porto e cada vila) tem o seu. Vender 200 de uma
// espécie num balcão derruba o preço dele pela metade, nunca abaixo de 30%,
// e a pressão cai 1% por segundo. A pressão também escorre para os balcões
// vizinhos (ver market_diffuse), então despejar peixe numa vila respinga nas
// de perto, mas não no mar todo.
#define MARKET_SATURATION 200000 // em milésimos de peixe
#define MARKET_MIN_PCT 30
// Procura: quanto o balcão quer de cada espécie, em % do preço base. Peixe
// que sobra no bioma do balcão vale menos ali, peixe raro ali vale mais.
#define DEMAND_MIN 70
#define DEMAND_MAX 150
#define DEMAND_BIOME 20                    // +-20% pelo bioma
#define DEMAND_NOISE 10                    // +-10% de cada balcão (semente)
#define DEMAND_DRIFT 5                     // a cada troca, anda até +-5%
#define DEMAND_DRIFT_MAX 15                // e nunca se afasta mais que 15% do inicial
#define DEMAND_DRIFT_EVERY (600 * TICK_HZ) // 10 min
// Procura adaptativa (v1.3): a cada 10 min, cada balcão compara o que recebeu
// de cada espécie com o que o mar todo vendeu dela. Recebeu bem mais que a sua
// parte: a procura cai; bem menos: sobe ("está faltando tainha aqui"). Espécie
// que ninguém traz em lugar nenhum sobe em todos. Sem vendas, volta devagar
// para a procura inicial. Desligada, vale a deriva por sorteio da v1.2.
#define DEMAND_ADAPT_MAX 30   // nunca se afasta mais que 30% do inicial
#define DEMAND_ADAPT_MIN_FISH 20 // com menos peixe vendido ali na janela, não tira conclusão
#define DEMAND_ADAPT_BIG 5    // passo quando a diferença é grande (2x ou metade)
#define DEMAND_ADAPT_SMALL 2  // passo quando é pequena (25% a mais ou a menos)
#define DEMAND_ADAPT_NOISE 1  // +-1% de sorteio, para dois balcões iguais não andarem juntos
// Regiões econômicas: depois de ajustar, o "gosto" aprendido (a distância da
// procura até a inicial) escorre entre balcões vizinhos, como a pressão: a menos
// de DIFFUSE_RANGE, troca DEMAND_DIFFUSE_PCT da diferença, menos quanto mais longe.
// Vizinhos ficam parecidos, regiões longe continuam diferentes. A inicial (o
// bioma) não escorre: só o que foi aprendido.
#ifndef DEMAND_DIFFUSE_PCT // o sim pode trocar: -DDEMAND_DIFFUSE_PCT=0
#define DEMAND_DIFFUSE_PCT 10
#endif
// Difusão: a cada 5 s, cada par de balcões a menos de 512 células troca 1% da
// diferença de pressão, menos quanto mais longe.
#define DIFFUSE_EVERY (5 * TICK_HZ)
#define DIFFUSE_RANGE 512
#define DIFFUSE_PCT 1

// Ecossistema: o mar é dividido em regiões de 32x32 células, e cada uma tem
// um estoque de peixe. Pescar tira do estoque, e com menos peixe a chance de
// pescar ali cai junto. O estoque volta sozinho com o tempo.
#define REGION_SIZE 32
#define STOCK_MAX 250                   // cabe num uint8_t
#define STOCK_REGEN_EVERY (5 * TICK_HZ) // a cada 5 s as regiões crescem
#define STOCK_GROWTH 2500               // maior = cresce mais devagar
#define SCHOOL_MIN_STOCK (STOCK_MAX / 5) // com menos de 20% o cardume vai embora

typedef enum { SLOT_FREE = 0, SLOT_CONNECTED, SLOT_PLAYING } slot_state_t;

typedef struct {
    slot_state_t state;
    int profile; // índice em g.profiles
    int32_t x, y;
    int8_t dx, dy;       // para onde o jogador quer ir (teclado)
    int32_t px, py;      // posição contínua, em 1/256 de célula (x e y são a célula: px >> 8)
    uint16_t angle;      // para onde a proa aponta: 0 = leste, 16384 = sul (y cresce para baixo), 65536 = volta inteira
    uint16_t speed_q;    // velocidade agora, em 1/16 de célula/s (vel é a parte inteira)
    uint16_t fish_dist;  // distância andada desde a última chance de pescar, em 1/256 de célula
    int8_t throttle, rudder; // acelerador e leme do C_STEER (-127 a 127)
    uint8_t steer_mode;  // 0 = teclado (dx, dy dizem para onde ir), 1 = C_STEER (acelerador e leme direto)
    uint8_t color;
    uint8_t speed;       // velocidade máxima, células por segundo
    uint8_t vel;         // velocidade agora em células/s (speed_q / 16): sobe até `speed` e cai devagar
    uint8_t blocked;
    uint8_t reload;
    uint8_t grabbed;    // ticks que ainda fica preso pelo Tentáculo do Kraken
    uint32_t next_spin; // tick em que a roleta da sereia libera de novo
    uint16_t capacity;
    int16_t stats[STAT_COUNT];
    int16_t market; // balcão dos preços que o jogador recebeu por último (ver market_near)
    uint8_t ai;     // 1 = pescador NPC: sem conexão, quem aperta as "teclas" é npc_think()
    uint32_t boto_grudge; // até esse tick os botos fogem dele (atirou num boto)
} player_t;

typedef struct {
    uint8_t alive;
    uint16_t x, y;
    uint8_t r, species;
    uint32_t expires;
} school_t;

typedef struct {
    uint8_t alive;
    uint8_t owner;       // slot de quem atirou, ou KILLER_PREDATOR + tipo do bicho
    uint8_t speed;       // células por tick
    uint8_t left;        // células que ainda pode andar
    int32_t x, y;        // em 1/SUB de célula
    int32_t ux, uy;      // um passo de 1 célula na direção do tiro, em 1/SUB
    uint16_t damage;
    uint8_t fx;          // poder da arma que atirou (weapon_fx_t)
} shot_t;

// Bag ou coroa boiando no mar, esperando alguém passar por cima.
typedef struct {
    uint8_t alive;
    uint8_t npc; // bag de um pescador NPC: o `owner` dela não é de nenhum perfil
    uint16_t x, y;
    uint32_t expires;
    loot_t loot;
} drop_t;

// Lugares com NPC: perto deles ninguém toma tiro. O porto e a pedra da
// sereia (que só se sabe onde fica depois de gerar o mapa, em game_init).
typedef struct {
    int32_t x, y;
    int16_t r;
} safe_zone_t;

typedef struct {
    uint8_t alive, kind;
    int32_t x, y;
    int16_t hp;
    int8_t target;       // slot do barco que ele caça (-1 = nenhum)
    uint8_t heading;     // para onde nada quando só está passeando (0 a 7)
    uint8_t move_budget; // em décimos de célula, igual ao barco
    uint8_t bite;        // ticks até poder morder de novo
    uint8_t grabbed;     // ticks que ainda fica preso pelo Tentáculo
    uint8_t summoned;    // chamado pelo Cthulhu: a mordida conta como golpe dele
    uint32_t expires;    // água-viva: tick em que a mancha some (0 = não some sozinho)
    uint8_t mode;        // jacaré: PMODE_REST, _LUNGE ou _HOME; orca: PMODE_FLEE quando ferida
    uint8_t stolen;      // barracuda: peixes que já roubou
    int16_t prey;        // orca: vaga do tubarão que ela caça (-1 = nenhum)
    int32_t hx, hy;      // jacaré: o lugar onde ele espera
} predator_t;
// O que o jacaré e a orca estão fazendo.
enum { PMODE_REST = 0, PMODE_LUNGE = 1, PMODE_HOME = 2, PMODE_FLEE = 3 };

// O evento do mundo que está acontecendo agora (só um por vez).
typedef struct {
    uint8_t kind;  // WORLD_* (WORLD_NONE = nada acontecendo)
    int32_t x, y;
    int16_t r;
    int8_t dx, dy; // para onde sopra o vento da tempestade
    uint32_t ends; // tick em que acaba
} world_event_t;

// O clima agora e quando ele muda.
typedef struct {
    uint8_t kind;  // WEATHER_*
    uint32_t ends; // tick em que muda (para limpo ou para o próximo)
} weather_t;

#define BOSS_MOVES_MAX 4 // golpes na lista de cada boss (o último só na fase 2)

// Cada boss: vida (base + um tanto por jogador online), tamanho, prêmio e arma única.
typedef struct {
    uint16_t hp_base, hp_per_player;
    uint8_t r; // raio do corpo: o tiro acerta a até r células do centro
    uint32_t bounty_cents;
    uint8_t weapon;
} boss_info_t;

static const boss_info_t BOSSES[BOSS_COUNT] = {
    [BOSS_MEGALODON] = {600, 300, 2, 150000, ITEM_DENTE},
    [BOSS_KRAKEN] = {900, 450, 3, 250000, ITEM_TENTACULO},
    [BOSS_CTHULHU] = {1500, 600, 4, 500000, ITEM_CAJADO},
};

typedef struct {
    uint8_t kind;        // BOSS_* (BOSS_NONE = nenhum no mar)
    int32_t x, y;
    int16_t hp, hp_max;
    int8_t target;       // slot do barco que ele persegue (-1 = nenhum)
    uint8_t heading;     // para onde nada sem alvo (0 a 7)
    uint8_t move_budget; // em décimos de célula
    uint8_t grabbed;     // preso pelo Tentáculo (sim, até o boss)
    uint8_t phase;       // 1, ou 2 abaixo de metade da vida
    uint8_t slot;        // índice do golpe de agora em BOSS_MOVES[kind]
    uint8_t move;        // BMOVE_* do golpe de agora (BMOVE_NONE = nenhum)
    uint8_t stage;       // BSTAGE_*: chegando, avisando, batendo, descansando
    uint8_t timer;       // ticks que faltam nessa etapa
    uint8_t spin;        // o anel do Cthulhu gira meia casa a cada vez
    uint8_t repeats;     // quantas vezes seguidas usou o golpe `slot`
    uint16_t move_count; // golpes nessa aparição
    int32_t tx, ty;      // onde o golpe vai bater (o cliente desenha o aviso)
    int32_t dealt, taken; // dano dado e levado desde o começo do golpe (a nota do bandido)
    uint32_t ends;       // tick em que vai embora
    uint16_t dmg[MAX_PLAYERS]; // dano que cada slot deu nele
    uint8_t hitmask[MAX_PLAYERS]; // quem esse golpe já acertou (cada um apanha uma vez)
} boss_t;

// Zonas seguras fixas. As das vilas e da sereia vêm das estruturas (in_safe_zone).
enum { ZONE_PORT = 0, ZONE_ARMORY, SAFE_ZONE_COUNT };

// Estruturas: vilas e pedras da sereia não são mais fixas. Cada região do
// mapa pode ter uma, sorteada pela semente (sempre a mesma no mesmo mapa). O
// servidor só descobre o que tem numa região quando algum barco chega perto
// (as 3x3 regiões em volta dele), porque achar o cais precisa olhar os tiles.
#define STRUCT_SLOTS 2048  // hash por região; com metade cheia (1024 regiões vistas), recomeça do zero
#define MAX_VILLAGES 200   // vilas com catálogo e encomenda; SHOP_VILLAGE + índice cabe num u8
#define STRUCT_SEARCH 48   // o cais ou a pedra fica a até 48 células do centro da região
#define VILLAGE_CHANCE 3   // 1 em 3 regiões de Mangue ou Arquipélago tem vila
#define MERMAID_CHANCE 2   // 1 em 2 regiões de Recife tem pedra da sereia

enum { STRUCT_NONE = 0, STRUCT_VILLAGE, STRUCT_MERMAID };

// Um balcão de venda: o do porto ou o de uma vila.
typedef struct {
    uint32_t pressure[FISH_COUNT]; // milésimos de peixe vendidos ali, caindo com o tempo
    uint8_t demand[FISH_COUNT];    // procura agora, em %
    uint8_t base[FISH_COUNT];      // procura inicial: a deriva fica perto dela
    uint32_t recent[FISH_COUNT];   // peixes comprados desde a última troca de procura
} market_t;

typedef struct {
    int16_t rx, ry;
    uint8_t used, kind; // kind: STRUCT_*
    int32_t x, y;       // cais da vila ou pedra da sereia
    int16_t village;    // índice em g.villages (só vila)
} structure_t;

// Cais de uma vila: a célula de água colada na ilha onde o barco encosta.
typedef struct {
    int32_t x, y;
    uint8_t fav; // espécie que ela paga mais caro
    market_t market;
    // Catálogo do mascate. Vendido: base = ITEM_NONE até a próxima troca.
    item_t offer[PEDDLER_ITEMS];
    uint8_t offer_enchant[PEDDLER_ITEMS];
    // Encomenda: quantos peixes de que espécie. Cada perfil entrega uma vez
    // por catálogo (um bit por perfil, zerado na troca).
    uint8_t quest_species;
    uint8_t quest_count;
    uint8_t quest_done[MAX_PROFILES / 8];
} village_t;

// Regiões de teste: o cliente gera estas assim que entra e confere com o
// checksum do servidor. Ficam perto do porto, no mar distante e no abismo
// (anel 40), para pegar diferença em qualquer parte da conta dos biomas.
#define PROBE_COUNT 8
static const int8_t PROBES[PROBE_COUNT][2] = {{0, 0}, {1, 0}, {0, -1}, {-2, 2}, {3, -3}, {-7, 5}, {12, 9}, {-40, -25}};

// Estoque esparso: a tabela só guarda as regiões de 32x32 que alguém pescou e
// que ainda não encheram de novo. Região fora da tabela está cheia.
#define STOCK_SLOTS 8192 // potência de 2; fica no máximo meio cheia (4096 regiões)
typedef struct {
    int16_t rx, ry; // região (célula / REGION_SIZE): até 2048, cabe em int16
    uint8_t used, stock;
} stock_cell_t;

// Pescador NPC: o cérebro (qual estratégia usar) e o plano da viagem de agora
// (como executar a estratégia, com regras fixas). Ver "pescadores NPC".
typedef enum { NPC_GOING = 0, NPC_FISHING, NPC_RETURNING } npc_phase_t;

typedef struct {
    brain_t brain;          // brain.current = estratégia da viagem (NPC_NEAR_HOME...)
    uint8_t phase;          // npc_phase_t
    uint8_t replans;        // quantas vezes recalculou o caminho nesta perna
    uint8_t still;          // ticks sem sair do lugar
    int32_t area_x, area_y; // centro de onde vai pescar
    int school;             // cardume que está seguindo (-1 = nenhum)
    int shop;               // balcão onde vai vender (0 = porto, 1 + v = vila v)
    int32_t last_x, last_y;
    uint32_t trip_start;    // tick em que a viagem começou
    uint32_t fish_start;    // tick em que começou a pescar
    uint32_t next_turn;     // pescando andando: quando muda de rumo
    uint32_t money_start;   // dinheiro no começo da viagem
    int32_t home_x, home_y; // cais de casa: o do porto ou o de uma vila
    uint8_t villager;       // 1 = mora numa vila (vai embora quando ninguém está perto)
    path_t path;
    // Só do pirata (passo 9). Ver "piratas".
    uint8_t pirate;         // 1 = pirata: não pesca nem vende, caça barcos
    uint8_t arm;            // como escolheu a presa desta caçada (PIRATE_RICH...)
    int8_t prey;            // slot do barco que está caçando (-1 = nenhum)
    uint32_t hunt_start;    // tick em que a caçada começou
    uint64_t loot_start;    // quanto o porão valia (no porto) no começo da caçada
    uint16_t dmg_start;     // e quanta avaria tinha
    int32_t bag_x, bag_y;   // onde afundou a presa: vai pegar a bag dela
} npc_t;

// Um favor do quadro (ver "quadro de favores"). kind = 0: gaveta vazia.
#define FAVOR_MAX 16 // cabe no S_FAVORS (buffer de 1 KB)
typedef struct {
    uint8_t kind;       // FAVOR_DELIVERY, FAVOR_ESCORT, FAVOR_RESCUE
    uint8_t state;      // FAVOR_OPEN ou FAVOR_TAKEN
    uint8_t species;    // entrega: a espécie
    uint8_t count;      // entrega: quantos peixes; escolta: quantos minutos
    int16_t poster;     // perfil de quem pediu
    int16_t helper;     // perfil de quem aceitou (gente); -1 = ninguém
    int16_t helper_npc; // slot do pescador NPC que aceitou; -1 = nenhum
    int32_t x, y;       // entrega: o balcão; escolta e socorro: onde foi pedido
    uint32_t reward;    // em garantia, em centavos
    uint32_t posted;    // tick em que foi pedido
    uint32_t deadline;  // tick em que o prazo acaba
    uint32_t progress;  // escolta: ticks juntos no mar; socorro: ticks parado do lado
} favor_t;

static struct {
    uint32_t seed, tick, rng;
    uint32_t probe_sum[PROBE_COUNT]; // checksum das regiões de teste, para o cliente conferir
    game_send_fn send;
    player_t players[MAX_PLAYERS];
    school_t schools[MAX_SCHOOLS];
    shot_t shots[MAX_SHOTS];
    drop_t drops[MAX_DROPS];
    profile_t profiles[MAX_PROFILES];
    market_t port_market; // balcão 0; a vila v é o balcão 1 + v
    safe_zone_t safe_zones[SAFE_ZONE_COUNT];
    stock_cell_t stock[STOCK_SLOTS]; // só as regiões pescadas (ver stock_find)
    int stock_used;
    structure_t structures[STRUCT_SLOTS]; // o que tem em cada região já vista (ver struct_resolve)
    int struct_used;
    village_t villages[MAX_VILLAGES]; // as vilas já descobertas, na ordem em que apareceram
    int village_count;
    uint32_t catalog_ends; // tick em que os mascates trocam o catálogo
    predator_t predators[MAX_PREDATORS];
    uint32_t next_shark; // tick em que pode nascer outro tubarão
    world_event_t event;
    uint32_t next_event; // tick em que começa o próximo evento
    int ghost;           // índice do navio fantasma em `predators` (-1 = não tem)
    uint16_t ghost_dmg[MAX_PLAYERS]; // dano que cada slot deu nele
    boss_t boss;
    brain_t boss_brain[BOSS_COUNT]; // o que cada tipo de boss aprendeu (fica entre uma aparição e outra)
    uint32_t next_boss; // tick em que aparece o próximo boss
    weather_t weather;
    profile_t npc_profiles[NPC_MAX]; // perfis dos NPCs: só na memória, nunca salvos
    npc_t npcs[NPC_MAX];             // o cérebro e o plano de cada NPC (slot HUMAN_SLOTS + i)
    uint32_t npc_trips, npc_deaths, npc_tows, npc_left;
    int npc_per_village; // game_village_npcs
    brain_t pirate_brain; // um cérebro só para todos os piratas: o que um aprende, os outros sabem
    uint32_t next_pirate; // quando pode nascer o próximo pirata
    uint8_t pirate_names; // quantos piratas já nasceram (para variar o nome)
    uint32_t pirate_hunts, pirate_kills, pirates_sunk; // para a simulação
    int fixed_demand;    // game_adaptive_market(0): volta a deriva por sorteio da v1.2
    favor_t favors[FAVOR_MAX];
    int favors_dirty; // mudou algo: manda o S_FAVORS no fim do tick
    uint32_t favors_posted, favors_done, favors_by_npc, favors_expired; // para a simulação
    uint32_t sold;   // peixes vendidos desde o game_init (para a simulação)
    uint64_t earned; // e quanto pagaram, em centavos
} g;

static void npc_died(int slot, int killer); // na seção dos pescadores NPC
static void npc_think(int slot);
static int is_pirate(int slot); // na seção dos piratas
static void pirate_sank(int pirate, int x, int y);
static void pirate_pick_up(int slot);
static void favor_try_deliver(int slot);  // quadro de favores (mais abaixo)
static void favor_poster_died(int profile);
static void favor_post(int slot, uint8_t kind, uint8_t a, uint8_t count, uint32_t reward);
static void favor_take(int slot, uint8_t index);
static void favor_cancel(int slot, uint8_t index);
static void send_favors(int slot);

static uint8_t out[1024];

// --- utilidades -------------------------------------------------------------

static uint32_t rnd(void) {
    uint32_t x = g.rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return g.rng = x;
}
static uint32_t rnd_below(uint32_t n) { return rnd() % n; }
static int chance_permille(uint32_t pm) { return rnd_below(1000) < pm; }

static tile_t tile(int32_t x, int32_t y) { return chunks_tile(x, y); }

// Procura a região (rx, ry) na tabela de estoque (hash com sondagem linear).
// Se não achar e `create` for 1, entra com o estoque cheio. Devolve NULL se
// não achou (e não criou) ou se a tabela já está meio cheia: aí a região fica
// cheia para sempre até a próxima limpeza, o que só acontece com milhares de
// regiões pescadas ao mesmo tempo.
static stock_cell_t *stock_slot(int rx, int ry, int create) {
    for (uint32_t i = world_hash(rx, ry, 0x570C) & (STOCK_SLOTS - 1);; i = (i + 1) & (STOCK_SLOTS - 1)) {
        stock_cell_t *c = &g.stock[i];
        if (!c->used) {
            if (!create || g.stock_used >= STOCK_SLOTS / 2) return NULL;
            *c = (stock_cell_t){(int16_t)rx, (int16_t)ry, 1, STOCK_MAX};
            g.stock_used++;
            return c;
        }
        if (c->rx == rx && c->ry == ry) return c;
    }
}

// A região da célula (x, y) na tabela.
static stock_cell_t *stock_find(int x, int y, int create) {
    x = x < 0 ? 0 : x >= MAP_W ? MAP_W - 1 : x;
    y = y < 0 ? 0 : y >= MAP_H ? MAP_H - 1 : y;
    return stock_slot(x / REGION_SIZE, y / REGION_SIZE, create);
}

// Estoque da região onde fica a célula (x, y): fora da tabela = cheia.
static int stock_get(int x, int y) {
    const stock_cell_t *c = stock_find(x, y, 0);
    return c ? c->stock : STOCK_MAX;
}

// Chance de pescar (por mil) ajustada pelo estoque: região cheia = chance
// inteira, região pela metade = metade da chance, região vazia = nada.
static uint32_t with_stock(uint32_t permille, int x, int y) {
    return permille * (uint32_t)stock_get(x, y) / STOCK_MAX;
}

// Bioma da região onde fica a célula (x, y).
static biome_t biome_at(int x, int y) {
    return world_region_biome(world_region_of(x), world_region_of(y), g.seed);
}

// O perfil do barco. O NPC tem o dele à parte (g.npc_profiles), para não
// ocupar vaga de gente, não entrar no ranking e nunca ser salvo.
static profile_t *prof(const player_t *p) { return p->ai ? &g.npc_profiles[p->profile] : &g.profiles[p->profile]; }

// Pessoa jogando (não NPC). Spawns, eventos, bosses e /status contam só elas.
static int is_human(const player_t *p) { return p->state == SLOT_PLAYING && !p->ai; }

static void save(const player_t *p) {
    if (!p->ai) storage_save(p->profile, prof(p));
}
static int level(const profile_t *pr, int part) {
    return pr->boat[part] < BOAT_LEVELS ? pr->boat[part] : BOAT_LEVELS - 1;
}

static int hp_max(const player_t *p) { return p->stats[STAT_HP] > 1 ? p->stats[STAT_HP] : 1; }
static int hp(const player_t *p) {
    int h = hp_max(p) - prof(p)->damage;
    return h > 0 ? h : 0;
}

static int hold_count(const player_t *p) {
    int n = 0;
    for (int i = 0; i < FISH_COUNT; i++) n += prof(p)->hold[i];
    return n;
}

static int at_dock(const player_t *p) {
    return p->x >= DOCK_X - 1 && p->x <= DOCK_X + 1 && p->y >= DOCK_Y - 1 && p->y <= DOCK_Y + 1;
}

// Distância² em 64 bits: no mundo de 65536 células, dx² + dy² passa de 32 bits.
static int64_t dist2(int dx, int dy) { return (int64_t)dx * dx + (int64_t)dy * dy; }

// Na seção "estruturas", mais abaixo.
static const structure_t *struct_get(int rx, int ry);
static void struct_resolve_near(int x, int y);

// Estrutura do tipo `kind` a até `reach` células (num quadrado) de (x, y).
// Olha só as 3x3 regiões em volta, e só as já descobertas: perto dos barcos
// elas sempre estão.
static const structure_t *struct_near(int x, int y, int kind, int reach) {
    int rx0 = world_region_of(x), ry0 = world_region_of(y);
    for (int ry = ry0 - 1; ry <= ry0 + 1; ry++)
        for (int rx = rx0 - 1; rx <= rx0 + 1; rx++) {
            const structure_t *s = struct_get(rx, ry);
            if (s && s->kind == kind && s->x >= x - reach && s->x <= x + reach && s->y >= y - reach && s->y <= y + reach)
                return s;
        }
    return 0;
}

static int in_safe_zone(int x, int y) {
    for (int i = 0; i < SAFE_ZONE_COUNT; i++) {
        const safe_zone_t *z = &g.safe_zones[i];
        if (z->r <= 0) continue; // forte que não coube no mapa
        int dx = x - z->x, dy = y - z->y;
        if (dist2(dx, dy) <= z->r * z->r) return 1;
    }
    const structure_t *s = struct_near(x, y, STRUCT_VILLAGE, VILLAGE_SAFE_R);
    if (s && dist2(x - s->x, y - s->y) <= VILLAGE_SAFE_R * VILLAGE_SAFE_R) return 1;
    s = struct_near(x, y, STRUCT_MERMAID, MERMAID_SAFE_R);
    return s && dist2(x - s->x, y - s->y) <= MERMAID_SAFE_R * MERMAID_SAFE_R;
}

// Índice da vila em cujo cais o barco está, ou -1.
static int at_village(const player_t *p) {
    for (int i = 0; i < g.village_count; i++) {
        const village_t *v = &g.villages[i];
        if (p->x >= v->x - 1 && p->x <= v->x + 1 && p->y >= v->y - 1 && p->y <= v->y + 1) return i;
    }
    return -1;
}

// Lojista e reparo: no porto ou em qualquer vila. O resto (estaleiro,
// mercenário, mecânico) continua só no porto.
static int at_shop(const player_t *p) { return at_dock(p) || at_village(p) >= 0; }

// No cais do forte do armeiro (r = 0: o forte não coube no mapa).
static int at_armory(const player_t *p) {
    const safe_zone_t *z = &g.safe_zones[ZONE_ARMORY];
    return z->r > 0 && p->x >= z->x - 1 && p->x <= z->x + 1 && p->y >= z->y - 1 && p->y <= z->y + 1;
}

static int near_mermaid(const player_t *p) { return struct_near(p->x, p->y, STRUCT_MERMAID, MERMAID_REACH) != 0; }

// Raiz quadrada inteira (arredonda para baixo).
static uint32_t isqrt(uint32_t n) {
    uint32_t r = 0, bit = 1u << 30;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= r + bit) {
            n -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

static int iabs(int v) { return v < 0 ? -v : v; }

static int far_from(int x, int y, int ox, int oy, int dist) {
    int dx = x - ox, dy = y - oy;
    return dist2(dx, dy) >= (int64_t)dist * dist;
}

// O mundo é enorme, mas só tem vida perto dos barcos. Cada barco tem uma
// "bolha" em volta (SPAWN_RANGE para cada lado), e o servidor mantém nela
// cardumes e tubarões conforme o bioma (BIOME_SCHOOL_PCT e BIOME_SHARKS).
// O que já está na bolha conta para todos os barcos que estão ali: barcos
// juntos dividem os bichos em vez de encher o mar. Assim só a parte perto
// dos barcos vira chunk.
#define SPAWN_RANGE 256
#define SCHOOLS_PER_BOAT 30 // no bioma "normal" (100%); a tabela abaixo muda por bioma
// Tubarão e cardume que ficam mais longe que isso de todos os barcos somem,
// e a vaga volta a nascer perto de alguém.
#define DESPAWN_RANGE 512

// Uma célula a até SPAWN_RANGE de (cx, cy), fora da tela de quem está lá
// (VIEW_RADIUS), para nada aparecer do nada na frente de ninguém.
static void cell_near(int cx, int cy, int *x, int *y) {
    int dx, dy;
    do { // sorteia de novo enquanto cair dentro da tela (cai lá 1 vez em 7, mais ou menos)
        dx = (int)rnd_below(2 * SPAWN_RANGE + 1) - SPAWN_RANGE;
        dy = (int)rnd_below(2 * SPAWN_RANGE + 1) - SPAWN_RANGE;
    } while (iabs(dx) <= VIEW_RADIUS && iabs(dy) <= VIEW_RADIUS);
    *x = cx + dx, *y = cy + dy;
}

// Perto de um barco sorteado entre os que estão jogando (sem ninguém, perto
// do porto). Para eventos e bosses, que são um só no mar todo.
static void random_cell(int *x, int *y) {
    int cx = PORT_X, cy = PORT_Y, online[MAX_PLAYERS], n = 0;
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (is_human(&g.players[i])) online[n++] = i;
    if (n) {
        const player_t *p = &g.players[online[rnd_below((uint32_t)n)]];
        cx = p->x, cy = p->y;
    }
    cell_near(cx, cy, x, y);
}

// Quanto cada bioma tem de vida, olhando o bioma onde o barco está:
// cardumes em % de SCHOOLS_PER_BOAT, e tubarões por bolha.
static const uint8_t BIOME_SCHOOL_PCT[BIOME_COUNT] = {
    [BIOME_BAY] = 90, [BIOME_MANGROVE] = 110, [BIOME_ISLANDS] = 100,
    [BIOME_OPEN] = 80, [BIOME_REEF] = 120, [BIOME_ABYSS] = 50,
};
static const uint8_t BIOME_SHARKS[BIOME_COUNT] = {
    [BIOME_BAY] = 2, [BIOME_MANGROVE] = 3, [BIOME_ISLANDS] = 4,
    [BIOME_OPEN] = 6, [BIOME_REEF] = 5, [BIOME_ABYSS] = 8,
};
// Botos por bolha e manchas de água-viva por bolha.
static const uint8_t BIOME_BOTOS[BIOME_COUNT] = {
    [BIOME_BAY] = 4, [BIOME_MANGROVE] = 6, [BIOME_ISLANDS] = 3,
};
static const uint8_t BIOME_JELLY_BLOOMS[BIOME_COUNT] = {
    [BIOME_ISLANDS] = 1, [BIOME_OPEN] = 2, [BIOME_REEF] = 2, [BIOME_ABYSS] = 1,
};
// Cardumes de barracuda, jacarés e orcas por bolha.
static const uint8_t BIOME_BARRACUDA_SCHOOLS[BIOME_COUNT] = {
    [BIOME_ISLANDS] = 2, [BIOME_OPEN] = 1, [BIOME_REEF] = 3,
};
static const uint8_t BIOME_GATORS[BIOME_COUNT] = {
    [BIOME_MANGROVE] = 4,
};
static const uint8_t BIOME_ORCAS[BIOME_COUNT] = {
    [BIOME_OPEN] = 1, [BIOME_ABYSS] = 2,
};

// (x, y) está na bolha do barco?
static int in_bubble(const player_t *p, int x, int y) {
    return iabs(x - p->x) <= SPAWN_RANGE && iabs(y - p->y) <= SPAWN_RANGE;
}

// Longe de todos os barcos de gente? Sem ninguém jogando, nada está longe
// (nada some). Os NPCs não seguram cardume nem tubarão perto deles.
static int far_from_boats(int x, int y) {
    int any = 0;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        const player_t *p = &g.players[i];
        if (!is_human(p)) continue;
        if (!far_from(x, y, p->x, p->y, DESPAWN_RANGE)) return 0;
        any = 1;
    }
    return any;
}

// Célula onde o tiro está (arredonda para a mais perto).
static int shot_cell(int32_t v) { return (v + SUB / 2) / SUB; }

// --- mercado ----------------------------------------------------------------

// Balcão `id`: 0 é o porto, 1 + v é a vila v.
static market_t *market_get(int id) { return id == 0 ? &g.port_market : &g.villages[id - 1].market; }
static int market_count(void) { return 1 + g.village_count; }

static void market_pos(int id, int *x, int *y) {
    if (id == 0) *x = DOCK_X, *y = DOCK_Y;
    else *x = g.villages[id - 1].x, *y = g.villages[id - 1].y;
}

static int clamp_int(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// Distância "em quadrado": o maior entre |dx| e |dy|.
static int cheb(int dx, int dy) { return iabs(dx) > iabs(dy) ? iabs(dx) : iabs(dy); }

// Procura inicial: pelo bioma de onde o balcão fica, mais um tanto da semente
// (dois balcões no mesmo bioma não pagam igual).
static void market_init(market_t *m, int x, int y, biome_t biome) {
    *m = (market_t){0};
    for (int sp = 0; sp < FISH_COUNT; sp++) {
        uint16_t pct = fish_biome_pct(sp, biome);
        int d = 100 + (pct > 100 ? -DEMAND_BIOME : pct < 100 ? DEMAND_BIOME : 0);
        d += (int)(world_hash(x, y + sp, g.seed ^ 0xDE3A0) % (2 * DEMAND_NOISE + 1)) - DEMAND_NOISE;
        m->base[sp] = m->demand[sp] = (uint8_t)clamp_int(d, DEMAND_MIN, DEMAND_MAX);
    }
}

static uint32_t price_cents(const market_t *m, int sp) {
    uint32_t base = (uint32_t)SPECIES[sp].price_cents * m->demand[sp] / 100;
    uint32_t p = (uint32_t)((uint64_t)base * MARKET_SATURATION / (MARKET_SATURATION + m->pressure[sp]));
    uint32_t min = base * MARKET_MIN_PCT / 100;
    return p < min ? min : p;
}

// Balcão mais perto do barco (distância de Chebyshev). No cais de um balcão,
// é ele mesmo.
static int market_near(const player_t *p) {
    int best = 0, best_d = INT32_MAX;
    for (int id = 0; id < market_count(); id++) {
        int x, y;
        market_pos(id, &x, &y);
        int d = cheb(p->x - x, p->y - y);
        if (d < best_d) best_d = d, best = id;
    }
    return best;
}

// Vender: a pressão sobe no balcão, e ele lembra quanto recebeu.
static void market_sold(market_t *m, int sp, uint32_t count) {
    m->pressure[sp] += count * 1000;
    m->recent[sp] += count;
}

// A pressão escorre do balcão mais pressionado para o menos, entre vizinhos.
// O que sai de um entra no outro, então a soma não muda (só o decaimento tira).
static void market_diffuse(void) {
    int n = market_count();
    for (int a = 0; a < n; a++) {
        int ax, ay;
        market_pos(a, &ax, &ay);
        for (int b = a + 1; b < n; b++) {
            int bx, by;
            market_pos(b, &bx, &by);
            int d = cheb(ax - bx, ay - by);
            if (d >= DIFFUSE_RANGE) continue;
            market_t *ma = market_get(a), *mb = market_get(b);
            for (int sp = 0; sp < FISH_COUNT; sp++) {
                int64_t diff = (int64_t)ma->pressure[sp] - mb->pressure[sp];
                int64_t flow = diff * DIFFUSE_PCT * (DIFFUSE_RANGE - d) / (100 * DIFFUSE_RANGE);
                ma->pressure[sp] = (uint32_t)(ma->pressure[sp] - flow);
                mb->pressure[sp] = (uint32_t)(mb->pressure[sp] + flow);
            }
        }
    }
}

// A procura de cada balcão anda um pouco, sem sair de perto da inicial.
static void market_drift(void) {
    for (int id = 0; id < market_count(); id++) {
        market_t *m = market_get(id);
        for (int sp = 0; sp < FISH_COUNT; sp++) {
            int d = m->demand[sp] + (int)rnd_below(2 * DEMAND_DRIFT + 1) - DEMAND_DRIFT;
            d = clamp_int(d, m->base[sp] - DEMAND_DRIFT_MAX, m->base[sp] + DEMAND_DRIFT_MAX);
            m->demand[sp] = (uint8_t)clamp_int(d, DEMAND_MIN, DEMAND_MAX);
            m->recent[sp] = 0; // não usa, mas não deixa acumular
        }
    }
}

// Regiões econômicas: o desvio da procura (procura - inicial) escorre entre
// vizinhos. Arredonda o fluxo para o inteiro mais perto, senão diferença pequena
// nunca andaria.
static void market_diffuse_demand(void) {
    int n = market_count();
    for (int a = 0; a < n; a++) {
        int ax, ay;
        market_pos(a, &ax, &ay);
        for (int b = a + 1; b < n; b++) {
            int bx, by;
            market_pos(b, &bx, &by);
            int d = cheb(ax - bx, ay - by);
            if (d >= DIFFUSE_RANGE) continue;
            market_t *ma = market_get(a), *mb = market_get(b);
            for (int sp = 0; sp < FISH_COUNT; sp++) {
                int diff = (ma->demand[sp] - ma->base[sp]) - (mb->demand[sp] - mb->base[sp]);
                int scale = 100 * DIFFUSE_RANGE;
                int num = diff * DEMAND_DIFFUSE_PCT * (DIFFUSE_RANGE - d);
                int flow = (num + (num >= 0 ? scale / 2 : -scale / 2)) / scale;
                if (!flow) continue;
                ma->demand[sp] = (uint8_t)clamp_int(ma->demand[sp] - flow, DEMAND_MIN, DEMAND_MAX);
                mb->demand[sp] = (uint8_t)clamp_int(mb->demand[sp] + flow, DEMAND_MIN, DEMAND_MAX);
            }
        }
    }
}

// Passo da procura adaptativa para uma espécie num balcão. `local` e
// `local_total`: o que esse balcão recebeu (dela e de todas); `world` e
// `world_total`: o mesmo no mar todo. Compara as fatias: local/local_total
// contra world/world_total, sem dividir (multiplicando em cruz, em 64 bits).
static int demand_step(uint64_t local, uint64_t local_total, uint64_t world, uint64_t world_total) {
    if (world_total == 0) return 0;      // ninguém vendeu nada: nada a aprender
    if (world == 0) return DEMAND_ADAPT_SMALL; // ninguém traz essa espécie: falta em todo lugar
    if (local_total < DEMAND_ADAPT_MIN_FISH) return 0;
    uint64_t mine = local * world_total, fair = world * local_total; // fatia daqui x fatia do mar
    if (mine >= 2 * fair) return -DEMAND_ADAPT_BIG;
    if (4 * mine >= 5 * fair) return -DEMAND_ADAPT_SMALL;
    if (2 * mine <= fair) return DEMAND_ADAPT_BIG;
    if (5 * mine <= 4 * fair) return DEMAND_ADAPT_SMALL;
    return 0;
}

// A cada 10 min: a procura de cada balcão anda conforme o que ele recebeu
// (demand_step). Quem não aprendeu nada nessa janela volta 1% para a inicial.
static void market_adapt(void) {
    uint64_t world[FISH_COUNT] = {0}, world_total = 0;
    for (int id = 0; id < market_count(); id++)
        for (int sp = 0; sp < FISH_COUNT; sp++) world[sp] += market_get(id)->recent[sp];
    for (int sp = 0; sp < FISH_COUNT; sp++) world_total += world[sp];
    for (int id = 0; id < market_count(); id++) {
        market_t *m = market_get(id);
        uint64_t local_total = 0;
        for (int sp = 0; sp < FISH_COUNT; sp++) local_total += m->recent[sp];
        for (int sp = 0; sp < FISH_COUNT; sp++) {
            int d = m->demand[sp];
            int step = demand_step(m->recent[sp], local_total, world[sp], world_total);
            if (step == 0) step = d < m->base[sp] ? 1 : d > m->base[sp] ? -1 : 0;
            d += step + (int)rnd_below(2 * DEMAND_ADAPT_NOISE + 1) - DEMAND_ADAPT_NOISE;
            d = clamp_int(d, m->base[sp] - DEMAND_ADAPT_MAX, m->base[sp] + DEMAND_ADAPT_MAX);
            m->demand[sp] = (uint8_t)clamp_int(d, DEMAND_MIN, DEMAND_MAX);
            m->recent[sp] = 0;
        }
    }
    market_diffuse_demand();
}

static void market_decay(void) {
    for (int id = 0; id < market_count(); id++) {
        market_t *m = market_get(id);
        for (int sp = 0; sp < FISH_COUNT; sp++) m->pressure[sp] = m->pressure[sp] * 99 / 100;
    }
}

static int same_name(const char *a, const char *b) {
    for (;; a++, b++) {
        char ca = (*a >= 'A' && *a <= 'Z') ? *a + 32 : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? *b + 32 : *b;
        if (ca != cb) return 0;
        if (!ca) return 1;
    }
}

// --- envio ------------------------------------------------------------------

// NPC não tem conexão: o que iria para ele não vai para lugar nenhum.
static void send_w(int slot, const writer_t *w) {
    if (w->ok && !g.players[slot].ai) g.send(slot, w->buf, w->len);
}

static void send_all(const writer_t *w) {
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (g.players[i].state == SLOT_PLAYING) send_w(i, w);
}

static void send_error(int slot, uint8_t code) {
    writer_t w = writer(out, sizeof out);
    put_u8(&w, S_ERROR);
    put_u8(&w, code);
    send_w(slot, &w);
}

static void send_event(int slot, uint8_t kind, uint8_t species, uint16_t count, uint32_t value) {
    writer_t w = writer(out, sizeof out);
    put_u8(&w, S_EVENT);
    put_u8(&w, kind);
    put_u8(&w, species);
    put_u16(&w, count);
    put_u32(&w, value);
    send_w(slot, &w);
}

static npc_t *npc_of(int slot);

// Quem é o barco `id`. Para um NPC vai junto a estratégia da viagem atual,
// e ele é reapresentado a cada viagem nova (npc_start_trip).
static void write_player_info(writer_t *w, int id) {
    const player_t *p = &g.players[id];
    put_u8(w, S_PLAYER);
    put_u8(w, (uint8_t)id);
    put_u8(w, p->color);
    // Tipo: 0 gente, 1 pescador NPC, 2 pirata (desde a v18). No pirata, a
    // "estratégia" é como ele escolhe a presa (PIRATE_RICH...).
    put_u8(w, is_pirate(id) ? 2 : p->ai ? 1 : 0);
    put_u8(w, is_pirate(id) ? npc_of(id)->arm : p->ai ? (uint8_t)npc_of(id)->brain.current : 0);
    put_name(w, prof(p)->name);
}

// Preços do balcão mais perto do barco. Cada um recebe os seus.
static void send_prices(int slot) {
    if (slot < 0) {
        for (int i = 0; i < MAX_PLAYERS; i++)
            if (is_human(&g.players[i])) send_prices(i);
        return;
    }
    player_t *p = &g.players[slot];
    int id = market_near(p);
    const market_t *m = market_get(id);
    p->market = (int16_t)id;
    writer_t w = writer(out, sizeof out);
    put_u8(&w, S_PRICES);
    put_u8(&w, (uint8_t)id);
    for (int i = 0; i < FISH_COUNT; i++) put_u16(&w, (uint16_t)price_cents(m, i));
    send_w(slot, &w);
}

// Pontos do minimapa de um barco. Cardumes só até MARK_RANGE dele (o mapa
// grande mostra 2048 células), e no máximo MARK_SCHOOLS_MAX, para caber no
// buffer junto com bags, coroas e lugares.
#define MARK_RANGE 1024
#define MARK_SCHOOLS_MAX 120

static int near(int x, int y, int ox, int oy, int extra); // na tela do barco (mais abaixo)

static void send_marks_to(int slot) {
    const player_t *p = &g.players[slot];
    writer_t w = writer(out, sizeof out);
    put_u8(&w, S_MARKS);
    size_t count_at = w.len;
    put_u8(&w, 0);
    uint8_t n = 0, schools = 0;
    for (int i = 0; i < MAX_SCHOOLS && schools < MARK_SCHOOLS_MAX; i++) {
        const school_t *s = &g.schools[i];
        if (!s->alive || iabs(s->x - p->x) > MARK_RANGE || iabs(s->y - p->y) > MARK_RANGE) continue;
        schools++;
        put_u16(&w, s->x);
        put_u16(&w, s->y);
        put_u8(&w, MARK_SCHOOL);
        put_u8(&w, s->species);
        n++;
    }
    for (int i = 0; i < MAX_DROPS; i++) {
        const drop_t *d = &g.drops[i];
        if (!d->alive) continue;
        put_u16(&w, d->x);
        put_u16(&w, d->y);
        put_u8(&w, d->loot.kind == LOOT_BAG ? MARK_BAG : MARK_CROWN);
        put_u8(&w, 0);
        n++;
    }
    // Forte, vilas e sereia só aparecem quando estão na tela do barco: o
    // resto do mapa o jogador descobre navegando.
    const safe_zone_t *armory = &g.safe_zones[ZONE_ARMORY];
    if (armory->r > 0 && near(armory->x, armory->y, p->x, p->y, 0)) {
        put_u16(&w, (uint16_t)armory->x);
        put_u16(&w, (uint16_t)armory->y);
        put_u8(&w, MARK_ARMORY);
        put_u8(&w, 0);
        n++;
    }
    int rx0 = world_region_of(p->x), ry0 = world_region_of(p->y);
    for (int ry = ry0 - 1; ry <= ry0 + 1; ry++)
        for (int rx = rx0 - 1; rx <= rx0 + 1; rx++) {
            const structure_t *st = struct_get(rx, ry);
            if (!st || st->kind == STRUCT_NONE || !near(st->x, st->y, p->x, p->y, 0)) continue;
            put_u16(&w, (uint16_t)st->x);
            put_u16(&w, (uint16_t)st->y);
            put_u8(&w, st->kind == STRUCT_VILLAGE ? MARK_VILLAGE : MARK_MERMAID);
            put_u8(&w, st->kind == STRUCT_VILLAGE ? g.villages[st->village].fav : 0);
            n++;
        }
    out[count_at] = n;
    send_w(slot, &w);
}

// slot < 0: para todo mundo (cada um recebe os pontos perto dele).
static void send_marks(int slot) {
    if (slot >= 0) { send_marks_to(slot); return; }
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (is_human(&g.players[i])) send_marks_to(i);
}

// Os waypoints do jogador: só ele recebe.
static void send_waypoints(int slot) {
    const profile_t *pr = prof(&g.players[slot]);
    writer_t w = writer(out, sizeof out);
    put_u8(&w, S_WAYPOINTS);
    put_u8(&w, WAYPOINT_COUNT);
    for (int i = 0; i < WAYPOINT_COUNT; i++) {
        put_u16(&w, pr->waypoint[i][0]);
        put_u16(&w, pr->waypoint[i][1]);
    }
    send_w(slot, &w);
}

// Marca (ou apaga, com x = y = 0) o waypoint `index`. Qualquer ponto do mapa
// vale: é só uma anotação do jogador, o servidor só guarda.
static void set_waypoint(int slot, uint8_t index, int x, int y) {
    if (index >= WAYPOINT_COUNT) return;
    profile_t *pr = prof(&g.players[slot]);
    pr->waypoint[index][0] = (uint16_t)x;
    pr->waypoint[index][1] = (uint16_t)y;
    storage_save(g.players[slot].profile, pr);
    send_waypoints(slot);
}

// Em que slot do barco o item da bolsa está (0 = não está equipado).
static uint8_t equipped_slot(const profile_t *pr, int bag_index) {
    for (int e = 0; e < EQUIP_SLOTS; e++)
        if (pr->equipped[e] == bag_index + 1) return (uint8_t)(e + 1);
    return 0;
}

// Item da bolsa já com o encanto da sereia.
static item_info_t bag_info(const profile_t *pr, int index) {
    return item_info_enchanted(pr->bag[index], pr->enchant[index]);
}

// O servidor manda o item já "aberto" (raridade, afixos, números), então o
// cliente não precisa rodar o gerador.
// Um item "aberto" na rede: 17 bytes (o mesmo formato no S_INVENTORY e no S_CATALOG).
static void put_item(writer_t *w, const item_info_t *info, uint8_t equipped, uint8_t enchant) {
    put_u8(w, info->base);
    put_u8(w, info->rarity);
    put_u8(w, equipped);
    put_u8(w, enchant);
    for (int a = 0; a < MAX_AFFIXES; a++) put_u8(w, info->affix[a]);
    for (int s = 0; s < STAT_COUNT; s++) put_i16(w, info->stats[s]);
}

static void send_inventory(int slot) {
    const player_t *p = &g.players[slot];
    const profile_t *pr = prof(p);
    writer_t w = writer(out, sizeof out);
    put_u8(&w, S_INVENTORY);
    put_u8(&w, BAG_SIZE);
    for (int i = 0; i < BAG_SIZE; i++) {
        item_info_t info = bag_info(pr, i);
        put_item(&w, &info, equipped_slot(pr, i), pr->enchant[i]);
    }
    for (int s = 0; s < STAT_COUNT; s++) put_i16(&w, p->stats[s]);
    put_u16(&w, pr->kills);
    put_u16(&w, pr->deaths);
    put_u8(&w, LOOT_SLOTS);
    for (int i = 0; i < LOOT_SLOTS; i++) {
        const loot_t *l = &pr->loot[i];
        uint16_t fish = 0;
        for (int f = 0; f < FISH_COUNT; f++) fish += l->fish[f];
        put_u8(&w, l->kind);
        put_u16(&w, fish);
        put_name(&w, l->kind ? g.profiles[l->owner].name : "");
    }
    put_u8(&w, pr->has_mission);
    put_name(&w, pr->has_mission ? g.profiles[pr->mission_target].name : "");
    send_w(slot, &w);
}

static int profile_online(int index) {
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (is_human(&g.players[i]) && g.players[i].profile == index) return 1;
    return 0;
}

// Ranking = todos os perfis salvos (online ou não), os 10 mais ricos.
static void send_rank(int slot) {
    uint8_t picked[MAX_PROFILES] = {0};
    writer_t w = writer(out, sizeof out);
    put_u8(&w, S_RANK);
    size_t count_at = w.len;
    put_u8(&w, 0);
    uint8_t n = 0;
    for (; n < RANK_SIZE; n++) {
        int best = -1;
        for (int i = 0; i < MAX_PROFILES; i++) {
            if (!g.profiles[i].used || picked[i]) continue;
            if (best < 0 || g.profiles[i].money > g.profiles[best].money) best = i;
        }
        if (best < 0) break;
        picked[best] = 1;
        put_u32(&w, g.profiles[best].money);
        put_u8(&w, (uint8_t)profile_online(best));
        put_name(&w, g.profiles[best].name);
    }
    out[count_at] = n;
    slot < 0 ? send_all(&w) : send_w(slot, &w);
}

static uint8_t boat_look(const profile_t *pr) {
    return (uint8_t)(level(pr, PART_HULL) << 4 | level(pr, PART_SAIL));
}

static void send_boat(int slot) {
    const profile_t *pr = prof(&g.players[slot]);
    writer_t w = writer(out, sizeof out);
    put_u8(&w, S_BOAT);
    for (int i = 0; i < PART_COUNT; i++) put_u8(&w, (uint8_t)level(pr, i));
    send_w(slot, &w);
}

static int near(int x, int y, int ox, int oy, int extra) {
    int dx = x - ox, dy = y - oy;
    return dx >= -(VIEW_RADIUS + extra) && dx <= VIEW_RADIUS + extra && dy >= -(VIEW_RADIUS + extra) &&
           dy <= VIEW_RADIUS + extra;
}

// Perto o bastante para aparecer na tela e, na neblina, perto o bastante para ver.
static int visible(int x, int y, const player_t *p) {
    if (!near(x, y, p->x, p->y, 0)) return 0;
    if (g.weather.kind != WEATHER_FOG) return 1;
    int dx = x - p->x, dy = y - p->y;
    return dist2(dx, dy) <= FOG_VIEW * FOG_VIEW;
}

static int is_mad(const player_t *p); // na seção dos bosses

static int pred_hp_max(uint8_t kind) {
    switch (kind) {
    case PRED_GHOST: return GHOST_HP;
    case PRED_BOTO: return BOTO_HP;
    case PRED_JELLY: return JELLY_HP;
    case PRED_BARRACUDA: return BARRACUDA_HP;
    case PRED_GATOR: return GATOR_HP;
    case PRED_ORCA: return ORCA_HP;
    default: return SHARK_HP;
    }
}

static void send_state(int slot) {
    const player_t *p = &g.players[slot];
    const profile_t *pr = prof(p);
    writer_t w = writer(out, sizeof out);
    put_u8(&w, S_STATE);
    put_u32(&w, g.tick);
    put_u16(&w, (uint16_t)p->x);
    put_u16(&w, (uint16_t)p->y);
    put_u8(&w, (uint8_t)(p->px & 255)); // desde a v16: onde dentro da célula (0 a 255)
    put_u8(&w, (uint8_t)(p->py & 255));
    put_u16(&w, p->angle);
    put_u16(&w, p->speed_q);
    put_u32(&w, pr->money);
    put_u16(&w, p->capacity);
    put_u8(&w, p->speed);
    put_u8(&w, p->vel);
    put_u8(&w, (at_dock(p) ? STATE_AT_DOCK : 0) | (hp(p) == 0 ? STATE_BROKEN : 0) |
                   (in_safe_zone(p->x, p->y) ? STATE_SAFE : 0) | (near_mermaid(p) ? STATE_AT_MERMAID : 0) |
                   (at_village(p) >= 0 ? STATE_AT_VILLAGE : 0) | (p->grabbed ? STATE_GRABBED : 0) |
                   (is_mad(p) ? STATE_MAD : 0) | (at_armory(p) ? STATE_AT_ARMORY : 0));
    put_u16(&w, (uint16_t)hp(p));
    put_u16(&w, (uint16_t)hp_max(p));
    put_u8(&w, p->reload);
    for (int i = 0; i < FISH_COUNT; i++) put_u16(&w, pr->hold[i]);

    uint8_t online = 0;
    for (int i = 0; i < MAX_PLAYERS; i++) online += is_human(&g.players[i]);
    put_u8(&w, online);

    size_t count_at = w.len;
    put_u8(&w, 0);
    uint8_t n = 0;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        const player_t *o = &g.players[i];
        if (i == slot || o->state != SLOT_PLAYING || !visible(o->x, o->y, p)) continue;
        put_u8(&w, (uint8_t)i);
        put_u16(&w, (uint16_t)o->x);
        put_u16(&w, (uint16_t)o->y);
        put_u8(&w, (uint8_t)(o->px & 255));
        put_u8(&w, (uint8_t)(o->py & 255));
        put_u8(&w, (uint8_t)(o->angle >> 8));
        put_u8(&w, boat_look(prof(o)));
        put_u8(&w, (uint8_t)(hp(o) * 100 / hp_max(o)));
        n++;
    }
    out[count_at] = n;

    count_at = w.len;
    put_u8(&w, 0);
    n = 0;
    for (int i = 0; i < MAX_SCHOOLS; i++) {
        const school_t *s = &g.schools[i];
        if (!s->alive || !near(s->x, s->y, p->x, p->y, s->r)) continue;
        put_u16(&w, s->x);
        put_u16(&w, s->y);
        put_u8(&w, s->r);
        put_u8(&w, s->species);
        n++;
    }
    out[count_at] = n;

    count_at = w.len;
    put_u8(&w, 0);
    n = 0;
    for (int i = 0; i < MAX_SHOTS; i++) {
        const shot_t *sh = &g.shots[i];
        int x = shot_cell(sh->x), y = shot_cell(sh->y);
        if (!sh->alive || !near(x, y, p->x, p->y, 0)) continue;
        put_u16(&w, (uint16_t)x);
        put_u16(&w, (uint16_t)y);
        n++;
    }
    out[count_at] = n;

    // Desde a v7: estoque de peixe da região, bichos por perto e o evento do mundo.
    put_u8(&w, (uint8_t)(stock_get(p->x, p->y) * 100 / STOCK_MAX));
    count_at = w.len;
    put_u8(&w, 0);
    n = 0;
    for (int i = 0; i < MAX_PREDATORS && n < PRED_SEND_MAX; i++) {
        const predator_t *pd = &g.predators[i];
        if (!pd->alive || !visible(pd->x, pd->y, p)) continue;
        int max = pred_hp_max(pd->kind);
        put_u8(&w, pd->kind);
        put_u16(&w, (uint16_t)pd->x);
        put_u16(&w, (uint16_t)pd->y);
        put_u8(&w, (uint8_t)(pd->hp * 100 / max));
        n++;
    }
    out[count_at] = n;
    const world_event_t *ev = &g.event;
    put_u8(&w, ev->kind);
    put_u16(&w, (uint16_t)ev->x);
    put_u16(&w, (uint16_t)ev->y);
    put_u8(&w, (uint8_t)ev->r);
    put_u16(&w, (uint16_t)(ev->kind && ev->ends > g.tick ? (ev->ends - g.tick + TICK_HZ - 1) / TICK_HZ : 0));
    put_u8(&w, (uint8_t)ev->dx);
    put_u8(&w, (uint8_t)ev->dy);

    // Desde a v8: o boss. Vai para todo mundo, perto ou longe, para a barra de
    // vida aparecer na tela de quem está indo ajudar.
    const boss_t *b = &g.boss;
    put_u8(&w, b->kind);
    put_u16(&w, (uint16_t)b->x);
    put_u16(&w, (uint16_t)b->y);
    put_u8(&w, b->kind ? BOSSES[b->kind].r : 0);
    put_u16(&w, (uint16_t)(b->hp > 0 ? b->hp : 0));
    put_u16(&w, (uint16_t)b->hp_max);
    put_u16(&w, (uint16_t)(b->kind && b->ends > g.tick ? (b->ends - g.tick + TICK_HZ - 1) / TICK_HZ : 0));
    put_u8(&w, b->stage == BSTAGE_HIT); // até a v13: "está atacando" (o desenho fica vermelho)
    // Desde a v14: o golpe, a etapa, a fase e onde ele vai bater.
    put_u8(&w, b->move);
    put_u8(&w, b->stage);
    put_u8(&w, b->phase);
    put_u16(&w, (uint16_t)(b->kind ? b->tx : 0));
    put_u16(&w, (uint16_t)(b->kind ? b->ty : 0));

    // Desde a v9: o clima, igual no mapa todo.
    put_u8(&w, g.weather.kind);
    put_u16(&w, (uint16_t)(g.weather.ends > g.tick ? (g.weather.ends - g.tick + TICK_HZ - 1) / TICK_HZ : 0));
    send_w(slot, &w);
}

// --- regras -----------------------------------------------------------------

// Stats do barco = base + tudo o que está equipado.
static void update_stats(player_t *p) {
    const profile_t *pr = prof(p);
    memset(p->stats, 0, sizeof p->stats);
    p->stats[STAT_SPEED] = BASE_SPEED + SAIL_SPEED[level(pr, PART_SAIL)];
    p->stats[STAT_HP] = BASE_HP + HULL_HP[level(pr, PART_HULL)];
    p->capacity = HULL_CAPACITY[level(pr, PART_HULL)];
    for (int e = 0; e < EQUIP_SLOTS; e++) {
        if (!pr->equipped[e]) continue;
        item_info_t info = bag_info(pr, pr->equipped[e] - 1);
        for (int s = 0; s < STAT_COUNT; s++) p->stats[s] += info.stats[s];
    }
    int speed = p->stats[STAT_SPEED];
    if (hp(p) == 0 && speed > BROKEN_SPEED) speed = BROKEN_SPEED;
    p->speed = (uint8_t)(speed < 1 ? 1 : speed > MAX_SPEED ? MAX_SPEED : speed);
}

// Item novo na bolsa. Devolve o índice, ou -1 se a bolsa está cheia.
static int bag_add(profile_t *pr, item_t item) {
    for (int i = 0; i < BAG_SIZE; i++) {
        if (pr->bag[i].base == ITEM_NONE) {
            pr->bag[i] = item;
            pr->enchant[i] = 0;
            return i;
        }
    }
    return -1;
}

// Baú: um item aleatório de qualquer tipo (menos as armas únicas dos bosses).
static void give_random_item(int slot) {
    player_t *p = &g.players[slot];
    item_t item = item_new((uint8_t)(1 + rnd_below(ITEM_DROP_COUNT - 1)), rnd());
    if (bag_add(prof(p), item) < 0) {
        send_event(slot, EV_BAG_FULL, FISH_NONE, 0, 0);
        return;
    }
    send_event(slot, EV_ITEM, item.base, item_info(item).rarity, 0);
    send_inventory(slot);
}

static void equip(int slot, uint8_t index) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    if (index >= BAG_SIZE || pr->bag[index].base == ITEM_NONE) return;
    uint8_t current = equipped_slot(pr, index);
    if (current) {
        pr->equipped[current - 1] = 0; // já estava: desequipa
    } else {
        uint8_t kind = ITEM_BASES[pr->bag[index].base].kind;
        int e = kind == KIND_WEAPON ? EQUIP_WEAPON : kind == KIND_TOOL ? EQUIP_TOOL : EQUIP_BOOST;
        if (kind == KIND_BOOST) {
            // Boost vai no primeiro slot livre; com os 3 ocupados, troca o primeiro.
            for (int b = EQUIP_BOOST; b < EQUIP_SLOTS; b++)
                if (!pr->equipped[b]) { e = b; break; }
        }
        pr->equipped[e] = index + 1;
    }
    update_stats(p);
    send_inventory(slot);
}

static void discard(int slot, uint8_t index) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    if (index >= BAG_SIZE || pr->bag[index].base == ITEM_NONE) return;
    uint8_t current = equipped_slot(pr, index);
    if (current) pr->equipped[current - 1] = 0;
    pr->bag[index] = (item_t){0};
    pr->enchant[index] = 0; // o encanto vai junto com o item
    update_stats(p);
    send_inventory(slot);
}

static void find_spawn(player_t *p) {
    for (int i = 0; i < 200; i++) {
        int dx = (int)rnd_below(31) - 15, dy = (int)rnd_below(31) - 15;
        int d2 = dx * dx + dy * dy;
        int min = PORT_RADIUS + 2, max = PORT_RADIUS + 8;
        if (d2 < min * min || d2 > max * max) continue;
        if (!tile_is_water(tile(PORT_X + dx, PORT_Y + dy))) continue;
        p->x = PORT_X + dx;
        p->y = PORT_Y + dy;
        return;
    }
    p->x = DOCK_X;
    p->y = DOCK_Y + 1;
}

static void add_fish(int slot, uint8_t species, int n) {
    player_t *p = &g.players[slot];
    int room = p->capacity - hold_count(p);
    if (room <= 0) {
        if (g.tick % 50 == 0) send_event(slot, EV_HOLD_FULL, FISH_NONE, 0, 0);
        return;
    }
    // Não dá para pescar mais peixe do que a região tem.
    stock_cell_t *c = stock_find(p->x, p->y, 1);
    int stock = c ? c->stock : STOCK_MAX;
    int got = n < room ? n : room;
    if (got > stock) got = stock;
    if (got <= 0) return;
    if (c) c->stock = (uint8_t)(stock - got);
    prof(p)->hold[species] += got;
    send_event(slot, EV_CATCH, species, (uint16_t)got, 0);
    int luck = p->stats[STAT_LUCK] > 0 ? p->stats[STAT_LUCK] : 0;
    if (chance_permille(CHEST_PER_MILLE + (uint32_t)luck)) give_random_item(slot);
}

static void sell(int slot, uint8_t species) {
    player_t *p = &g.players[slot];
    if (!at_shop(p)) return;
    profile_t *pr = prof(p);
    int v = at_village(p);
    uint8_t fav = v >= 0 ? g.villages[v].fav : FISH_NONE;
    market_t *m = market_get(v >= 0 ? 1 + v : 0);
    uint32_t total = 0, count = 0;
    for (int i = 0; i < FISH_COUNT; i++) {
        if (species != FISH_NONE && species != i) continue;
        uint32_t n = pr->hold[i];
        if (!n) continue;
        uint32_t price = price_cents(m, i);
        if (i == fav) price = price * (100 + VILLAGE_BONUS_PCT) / 100;
        total += price * n;
        market_sold(m, i, n);
        count += n;
        pr->hold[i] = 0;
    }
    if (!count) { send_event(slot, EV_NOTHING_TO_SELL, species, 0, 0); return; }
    pr->money += total;
    g.sold += count;
    g.earned += total;
    send_event(slot, EV_SOLD, species, (uint16_t)count, total);
    send_prices(-1);
    send_rank(-1);
}

static const int8_t DIR_X[8] = {1, 1, 0, -1, -1, -1, 0, 1};
static const int8_t DIR_Y[8] = {0, 1, 1, 1, 0, -1, -1, -1};

static int dir_index(int dx, int dy) {
    for (int i = 0; i < 8; i++)
        if (DIR_X[i] == dx && DIR_Y[i] == dy) return i;
    return -1; // parado
}

// --- movimento contínuo (v1.3 passo 7b) --------------------------------------
//
// O barco tem posição em 1/256 de célula (px, py), proa num ângulo de 16 bits
// e velocidade em 1/16 de célula/s. Tudo em inteiros, com uma tabela de seno,
// para a simulação dar sempre o mesmo resultado com a mesma semente. A célula
// (x, y) continua valendo para o resto do jogo: pesca, tiros, cais, bichos.

// sen(i × 90° / 64) × 16384, de 0° a 90°.
static const int16_t SIN_Q14[65] = {
    0,     402,   804,   1205,  1606,  2006,  2404,  2801,  3196,  3590,  3981,  4370,  4756,
    5139,  5520,  5897,  6270,  6639,  7005,  7366,  7723,  8076,  8423,  8765,  9102,  9434,
    9760,  10080, 10394, 10702, 11003, 11297, 11585, 11866, 12140, 12406, 12665, 12916, 13160,
    13395, 13623, 13842, 14053, 14256, 14449, 14635, 14811, 14978, 15137, 15286, 15426, 15557,
    15679, 15791, 15893, 15986, 16069, 16143, 16207, 16261, 16305, 16340, 16364, 16379, 16384,
};

// Seno de um ângulo de 16 bits, × 16384 (o meio entre dois valores da tabela
// é uma reta: erro menor que 0,01%).
static int sin_q14(uint16_t a) {
    int i = a >> 8, frac = a & 255, q = i >> 6, j = i & 63;
    int v0 = q & 1 ? SIN_Q14[64 - j] : SIN_Q14[j];
    int v1 = q & 1 ? SIN_Q14[63 - j] : SIN_Q14[j + 1];
    int v = v0 + (v1 - v0) * frac / 256;
    return q >= 2 ? -v : v;
}
static int cos_q14(uint16_t a) { return sin_q14((uint16_t)(a + 16384)); }

#define ANGLE_45 8192 // 1/8 de volta
#define SPEED_Q 16    // speed_q por célula/s

// Quanto a proa gira por tick com o leme todo: o mesmo que antes (45° a
// cada RUDDER_TURN_TICKS), só que aos pouquinhos.
static int turn_rate(const player_t *p) {
    return ANGLE_45 / RUDDER_TURN_TICKS[level(prof(p), PART_RUDDER)];
}

// Teclado: a proa gira até apontar para a direção `want` (0 a 7, ver DIR_X),
// pelo lado mais curto, no máximo turn_rate por tick. Parado, vira na hora.
static void steer_to(player_t *p, int want) {
    uint16_t target = (uint16_t)(want * ANGLE_45);
    if (p->speed_q == 0) { p->angle = target; return; }
    int diff = (int16_t)(uint16_t)(target - p->angle), rate = turn_rate(p);
    p->angle = (uint16_t)(p->angle + (diff > rate ? rate : diff < -rate ? -rate : diff));
}

// C_STEER: o leme gira a proa proporcional (leme todo = turn_rate por tick).
static void steer_rudder(player_t *p, int rudder) {
    p->angle = (uint16_t)(p->angle + rudder * turn_rate(p) / 127);
}

// Acelerador: todo para a frente ganha 1 célula/s por tick (como antes); solto,
// o barco desliza e perde 1 célula/s a cada 2 ticks; para trás é freio.
static void accelerate(player_t *p, int throttle) {
    int v = p->speed_q, max = p->speed * SPEED_Q;
    if (throttle > 0) v += SPEED_Q * throttle / 127;
    else v -= SPEED_Q / 2 + (SPEED_Q / 2) * -throttle / 127;
    p->speed_q = (uint16_t)(v < 0 ? 0 : v > max ? max : v);
}

static void upgrade(int slot, uint8_t part) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    if (!at_dock(p) || part >= PART_COUNT || level(pr, part) >= BOAT_LEVELS - 1) return;
    int next = level(pr, part) + 1;
    uint32_t price = UPGRADE_PRICE[next];
    if (pr->money < price) { send_event(slot, EV_NO_MONEY, FISH_NONE, 0, price); return; }
    pr->money -= price;
    pr->boat[part] = (uint8_t)next;
    update_stats(p);
    save(p); // dinheiro gasto: salva já
    send_event(slot, EV_UPGRADED, part, (uint16_t)next, price);
    send_boat(slot);
    send_inventory(slot); // os stats do barco mudaram
    send_rank(-1);
}

static void repair(int slot) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    if (!at_shop(p)) return;
    int missing = hp_max(p) - hp(p);
    if (missing <= 0) return;
    uint32_t price = (uint32_t)missing * REPAIR_CENTS_PER_HP;
    if (pr->money < price) { send_event(slot, EV_NO_MONEY, FISH_NONE, 0, price); return; }
    pr->money -= price;
    pr->damage = 0;
    update_stats(p); // sai da avaria
    save(p);
    send_event(slot, EV_REPAIRED, FISH_NONE, (uint16_t)missing, price);
    send_rank(-1);
}

// Mercenário: fica com as bags dos outros e passa os peixes delas para o
// seu porão, até encher. Por coroa ele paga uma recompensa, menos pela do
// alvo da sereia: essa é ela quem quer.
static void mercenary(int slot) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    if (!at_dock(p)) return;
    int got = 0, crowns = 0, left = 0;
    for (int i = 0; i < LOOT_SLOTS; i++) {
        loot_t *l = &pr->loot[i];
        if (l->kind == LOOT_CROWN) {
            if (pr->has_mission && l->owner == pr->mission_target) continue;
            crowns++;
            *l = (loot_t){0};
        } else if (l->kind == LOOT_BAG) {
            int rest = 0;
            for (int f = 0; f < FISH_COUNT; f++) {
                int room = p->capacity - hold_count(p);
                int n = room <= 0 ? 0 : l->fish[f] < room ? l->fish[f] : room;
                pr->hold[f] += n;
                l->fish[f] -= n;
                got += n;
                rest += l->fish[f];
            }
            if (rest) left = 1; // porão cheio: a bag fica com o resto
            else *l = (loot_t){0};
        }
    }
    if (!got && !crowns) { send_event(slot, EV_MERC_NOTHING, (uint8_t)left, 0, 0); return; }
    uint32_t bounty = (uint32_t)crowns * CROWN_BOUNTY_CENTS;
    pr->money += bounty;
    save(p);
    send_event(slot, EV_MERC, (uint8_t)left, (uint16_t)got, bounty);
    send_inventory(slot);
    if (bounty) send_rank(-1);
}

// Roleta da sereia: pode roubar seu dinheiro, dar a missão de afundar
// alguém ou só cantar.
static void spin(int slot) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    if (g.tick < p->next_spin) {
        send_event(slot, EV_SPIN_WAIT, FISH_NONE, 0, (p->next_spin - g.tick + TICK_HZ - 1) / TICK_HZ);
        return;
    }
    p->next_spin = g.tick + SPIN_COOLDOWN;
    uint32_t r = rnd_below(100);
    if (r < 40) {
        uint32_t stolen = pr->money * STEAL_PCT / 100;
        if (stolen > STEAL_MAX_CENTS) stolen = STEAL_MAX_CENTS;
        pr->money -= stolen;
        save(p);
        send_event(slot, EV_SPIN_STEAL, FISH_NONE, 0, stolen);
        if (stolen) send_rank(-1);
        return;
    }
    if (r < 85) {
        // Alvo: alguém online, se tiver. Senão, qualquer capitão já criado.
        int online[MAX_PLAYERS], n_online = 0, n_any = 0;
        for (int i = 0; i < MAX_PLAYERS; i++)
            if (i != slot && is_human(&g.players[i])) online[n_online++] = i;
        for (int i = 0; i < MAX_PROFILES; i++) n_any += g.profiles[i].used && i != p->profile;
        int target = -1;
        if (n_online) {
            int hunted = online[rnd_below((uint32_t)n_online)];
            target = g.players[hunted].profile;
            send_event(hunted, EV_HUNTED, (uint8_t)slot, 0, 0);
        } else if (n_any) {
            int k = (int)rnd_below((uint32_t)n_any);
            for (int i = 0; i < MAX_PROFILES && target < 0; i++)
                if (g.profiles[i].used && i != p->profile && k-- == 0) target = i;
        }
        if (target >= 0) {
            pr->has_mission = 1;
            pr->mission_target = (uint8_t)target;
            save(p);
            send_inventory(slot); // leva o nome do alvo
            send_event(slot, EV_SPIN_MISSION, FISH_NONE, 0, 0);
            return;
        }
    }
    send_event(slot, EV_SPIN_NOTHING, FISH_NONE, 0, 0);
}

// Entregar a coroa do alvo: a sereia encanta um item aleatório da bolsa.
static void deliver_crown(int slot) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    int crown = -1;
    for (int i = 0; i < LOOT_SLOTS && crown < 0; i++)
        if (pr->loot[i].kind == LOOT_CROWN && pr->loot[i].owner == pr->mission_target) crown = i;
    if (crown < 0) { send_event(slot, EV_MISSION_WAIT, FISH_NONE, 0, 0); return; }

    int options[BAG_SIZE], n = 0;
    for (int i = 0; i < BAG_SIZE; i++)
        if (pr->bag[i].base != ITEM_NONE && pr->enchant[i] < ENCHANT_MAX) options[n++] = i;
    if (!n) { send_event(slot, EV_NOTHING_TO_ENCHANT, FISH_NONE, 0, 0); return; }

    int pick = options[rnd_below((uint32_t)n)];
    pr->enchant[pick]++;
    pr->loot[crown] = (loot_t){0};
    pr->has_mission = 0;
    update_stats(p); // se o item estava equipado, o barco já sente
    save(p);
    send_event(slot, EV_ENCHANT, pr->bag[pick].base, pr->enchant[pick], (uint32_t)pick);
    send_inventory(slot);
}

static void mermaid(int slot, uint8_t action) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    if (!near_mermaid(p)) return;
    if (action == MERMAID_GIVE_UP) {
        if (!pr->has_mission) return;
        pr->has_mission = 0;
        save(p);
        send_event(slot, EV_MISSION_GIVE_UP, FISH_NONE, 0, 0);
        send_inventory(slot);
    } else if (pr->has_mission) {
        deliver_crown(slot);
    } else {
        spin(slot);
    }
}

// Mecânico: dois itens do mesmo tipo viram um só, sorteado de novo pelo
// gerador. Sai no mínimo com a raridade do melhor dos dois; se os dois têm a
// mesma raridade, sai uma acima. O encanto maior fica.
static void combine(int slot, uint8_t a, uint8_t b) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    if (!at_dock(p) || a >= BAG_SIZE || b >= BAG_SIZE || a == b) return;
    item_t ia = pr->bag[a], ib = pr->bag[b];
    // Arma única não se combina: já é lendária e não existe outra igual.
    if (ia.base == ITEM_NONE || ia.base != ib.base || item_is_unique(ia.base)) {
        send_event(slot, EV_CANT_COMBINE, FISH_NONE, 0, 0);
        return;
    }

    uint8_t ra = item_info(ia).rarity, rb = item_info(ib).rarity;
    uint8_t want = ra > rb ? ra : rb;
    if (ra == rb && want < RARITY_LEGENDARY) want++;
    uint32_t price = COMBINE_PRICE[want];
    if (pr->money < price) { send_event(slot, EV_NO_MONEY, FISH_NONE, 0, price); return; }

    // Sorteia até sair no mínimo a raridade pedida (lendário é 1 em 100).
    item_t made = item_in_rarity(ia.base, want, RARITY_LEGENDARY, rnd());

    uint8_t ea = equipped_slot(pr, a), eb = equipped_slot(pr, b);
    if (eb) pr->equipped[eb - 1] = ea ? 0 : a + 1; // estava equipado: o novo fica no lugar
    pr->enchant[a] = pr->enchant[a] > pr->enchant[b] ? pr->enchant[a] : pr->enchant[b];
    pr->bag[a] = made;
    pr->bag[b] = (item_t){0};
    pr->enchant[b] = 0;
    pr->money -= price;
    update_stats(p);
    save(p);
    send_event(slot, EV_COMBINED, made.base, item_info(made).rarity, price);
    send_inventory(slot);
    send_rank(-1);
}

// Armeiro: vende arma nova com a raridade garantida; os números e afixos
// saem sorteados, como num baú. Só cobra se couber na bolsa.
static void buy_armory(int slot, uint8_t offer) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    if (!at_armory(p) || offer >= ARMORY_OFFERS) return;
    const armory_offer_t *o = &ARMORY[offer];
    if (pr->money < o->price) { send_event(slot, EV_NO_MONEY, FISH_NONE, 0, o->price); return; }
    item_t item = item_in_rarity(o->base, o->rarity, o->rarity, rnd());
    if (bag_add(pr, item) < 0) { send_event(slot, EV_BAG_FULL, FISH_NONE, 0, 0); return; }
    pr->money -= o->price;
    save(p); // dinheiro gasto: salva já
    send_event(slot, EV_BOUGHT, item.base, o->rarity, o->price);
    send_inventory(slot);
    send_rank(-1);
}

static uint32_t peddler_price(uint8_t enchant) { return PEDDLER_PRICE + PEDDLER_ENCHANT_PRICE * enchant; }

// Catálogo do mascate da vila onde o barco está (nada se não está numa vila).
static void send_catalog(int slot) {
    const player_t *p = &g.players[slot];
    int vi = at_village(p);
    if (vi < 0) return;
    const village_t *v = &g.villages[vi];
    writer_t w = writer(out, sizeof out);
    put_u8(&w, S_CATALOG);
    put_u8(&w, (uint8_t)vi);
    put_u16(&w, (uint16_t)((g.catalog_ends - g.tick) / TICK_HZ));
    put_u8(&w, PEDDLER_ITEMS);
    for (int k = 0; k < PEDDLER_ITEMS; k++) {
        item_info_t info = item_info_enchanted(v->offer[k], v->offer_enchant[k]); // vendido: tipo 0
        put_item(&w, &info, 0, v->offer[k].base ? v->offer_enchant[k] : 0);
        put_u32(&w, peddler_price(v->offer_enchant[k]));
    }
    put_u8(&w, v->quest_species);
    put_u8(&w, v->quest_count);
    put_u8(&w, (v->quest_done[p->profile / 8] >> (p->profile % 8)) & 1);
    send_w(slot, &w);
}

// Para todo mundo que está numa vila: depois de uma compra ou de uma troca.
static void send_catalogs(void) {
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (is_human(&g.players[i])) send_catalog(i);
}

// Mascate: quem chegar primeiro leva. O item vem com o encanto já posto.
static void buy_peddler(int slot, int village, uint8_t offer) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    if (village >= g.village_count || at_village(p) != village || offer >= PEDDLER_ITEMS) return;
    village_t *v = &g.villages[village];
    if (v->offer[offer].base == ITEM_NONE) { send_event(slot, EV_SOLD_OUT, FISH_NONE, 0, 0); return; }
    uint32_t price = peddler_price(v->offer_enchant[offer]);
    if (pr->money < price) { send_event(slot, EV_NO_MONEY, FISH_NONE, 0, price); return; }
    int index = bag_add(pr, v->offer[offer]);
    if (index < 0) { send_event(slot, EV_BAG_FULL, FISH_NONE, 0, 0); return; }
    pr->enchant[index] = v->offer_enchant[offer];
    pr->money -= price;
    save(p);
    send_event(slot, EV_BOUGHT, v->offer[offer].base, RARITY_EPIC, price);
    v->offer[offer] = (item_t){0}; // esgotado até a próxima troca
    send_inventory(slot);
    send_catalogs(); // quem mais está na vila vê o "vendido" na hora
    send_rank(-1);
}

// Encomenda: entrega os peixes pedidos. O preço é o do mercado agora, então
// se a turma vendeu muito dessa espécie, a encomenda paga menos. A entrega
// também pesa no mercado, como uma venda.
static void deliver(int slot) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    int vi = at_village(p);
    if (vi < 0) return;
    village_t *v = &g.villages[vi];
    uint8_t sp = v->quest_species, bit = (uint8_t)(1 << (p->profile % 8));
    if (v->quest_done[p->profile / 8] & bit) { send_event(slot, EV_QUEST_WAIT, sp, 0, 0); return; }
    if (pr->hold[sp] < v->quest_count) { send_event(slot, EV_QUEST_MISSING, sp, v->quest_count, pr->hold[sp]); return; }
    uint32_t pay = price_cents(&v->market, sp) * v->quest_count * QUEST_PAY_PCT / 100;
    pr->hold[sp] -= v->quest_count;
    market_sold(&v->market, sp, v->quest_count);
    pr->money += pay;
    v->quest_done[p->profile / 8] |= bit;
    save(p);
    send_event(slot, EV_QUEST_DONE, sp, v->quest_count, pay);
    give_random_item(slot); // o baú (se a bolsa estiver cheia, avisa)
    send_catalog(slot);
    send_prices(-1);
    send_rank(-1);
}

static void buy(int slot, uint8_t shop, uint8_t offer) {
    if (shop == SHOP_ARMORY) buy_armory(slot, offer);
    else if (shop >= SHOP_VILLAGE) buy_peddler(slot, shop - SHOP_VILLAGE, offer);
}

// Anda (dx, dy) em 1/256 de célula, no máximo meia célula (para não pular a
// costa). Se a célula da frente é terra, desliza pela costa no eixo que dá.
// Devolve 0 se bateu de frente.
static int try_move(player_t *p, int dx, int dy) {
    int nx = p->px + dx, ny = p->py + dy;
    if (tile_is_sailable(tile(nx >> 8, ny >> 8))) return p->px = nx, p->py = ny, 1;
    if (dx && tile_is_sailable(tile(nx >> 8, p->py >> 8))) return p->px = nx, 1;
    if (dy && tile_is_sailable(tile(p->px >> 8, ny >> 8))) return p->py = ny, 1;
    return 0;
}

static void crash(int slot) {
    player_t *p = &g.players[slot];
    int hit = p->vel >= CRASH_MIN_SPEED && !p->blocked && !at_shop(p);
    int dmg = p->vel * CRASH_DAMAGE;
    p->vel = 0;
    p->speed_q = 0;
    p->blocked = 1;
    if (!hit || hp(p) == 0) return;
    profile_t *pr = prof(p);
    pr->damage = (uint16_t)(pr->damage + dmg > hp_max(p) ? hp_max(p) : pr->damage + dmg);
    update_stats(p);
    send_event(slot, EV_CRASH, FISH_NONE, (uint16_t)dmg, (uint32_t)hp(p));
    if (hp(p) == 0) send_event(slot, EV_BROKEN, FISH_NONE, 0, 0);
}

// A arma equipada, ou NULL. O dano vem do item (raridade e afixos contam).
static const weapon_t *weapon(const player_t *p) {
    const profile_t *pr = prof(p);
    if (!pr->equipped[EQUIP_WEAPON]) return 0;
    return weapon_of(pr->bag[pr->equipped[EQUIP_WEAPON] - 1].base);
}

// Um tiro de (x, y) na direção de (tx, ty). Serve para os barcos e para o
// navio fantasma. Devolve 0 se não saiu (mira em cima de si ou mar lotado de tiros).
static int spawn_shot(uint8_t owner, int x, int y, int tx, int ty, uint8_t speed, uint8_t range, uint16_t damage,
                      uint8_t fx) {
    int dx = tx - x, dy = ty - y;
    uint32_t len = isqrt((uint32_t)(dx * dx + dy * dy));
    if (len == 0) return 0;
    for (int i = 0; i < MAX_SHOTS; i++) {
        shot_t *sh = &g.shots[i];
        if (sh->alive) continue;
        *sh = (shot_t){
            .alive = 1,
            .owner = owner,
            .speed = speed,
            .left = range,
            .x = x * SUB,
            .y = y * SUB,
            .ux = dx * SUB / (int32_t)len,
            .uy = dy * SUB / (int32_t)len,
            .damage = damage,
            .fx = fx,
        };
        return 1;
    }
    return 0;
}

static void fire(int slot, int tx, int ty) {
    player_t *p = &g.players[slot];
    const weapon_t *wp = weapon(p);
    if (!wp || p->reload) return;
    if (in_safe_zone(p->x, p->y)) { send_event(slot, EV_SAFE_ZONE, FISH_NONE, 0, 0); return; }
    uint16_t damage = (uint16_t)(p->stats[STAT_DAMAGE] > 1 ? p->stats[STAT_DAMAGE] : 1);
    if (!spawn_shot((uint8_t)slot, p->x, p->y, tx, ty, wp->speed, wp->range, damage, wp->fx)) return;
    p->reload = wp->reload;
    if (wp->fx == FX_SPREAD) {
        // Cajado: mais dois tiros, um de cada lado. Mirar em (4 * dx - dy, 4 * dy + dx)
        // abre uns 14 graus sem precisar de seno nem cosseno.
        int dx = tx - p->x, dy = ty - p->y;
        spawn_shot((uint8_t)slot, p->x, p->y, p->x + 4 * dx - dy, p->y + 4 * dy + dx, wp->speed, wp->range, damage, wp->fx);
        spawn_shot((uint8_t)slot, p->x, p->y, p->x + 4 * dx + dy, p->y + 4 * dy - dx, wp->speed, wp->range, damage, wp->fx);
    }
}

// Dente do Megalodon: quem acertou conserta o próprio barco com parte do dano.
static void leech(int shooter, int dmg) {
    if (shooter < 0) return;
    player_t *p = &g.players[shooter];
    profile_t *pr = prof(p);
    int heal = dmg * LEECH_PCT / 100;
    if (heal < 1) heal = 1;
    if (heal > pr->damage) heal = pr->damage;
    if (!heal) return;
    pr->damage = (uint16_t)(pr->damage - heal);
    update_stats(p); // saiu de "avariado" se estava
}

// Joga um saque no mar, numa célula de água perto de (x, y). Com o mar
// cheio de saques, o mais velho dá lugar ao novo.
static void drop_loot(int x, int y, const loot_t *loot, int npc) {
    int pick = 0;
    for (int i = 0; i < MAX_DROPS; i++) {
        if (!g.drops[i].alive) { pick = i; break; }
        if (g.drops[i].expires < g.drops[pick].expires) pick = i;
    }
    for (int tries = 0; tries < 20; tries++) {
        int nx = x + (tries ? (int)rnd_below(5) - 2 : 0), ny = y + (tries ? (int)rnd_below(5) - 2 : 0);
        if (!tile_is_water(tile(nx, ny))) continue;
        x = nx, y = ny;
        break;
    }
    g.drops[pick] = (drop_t){.alive = 1, .npc = (uint8_t)npc, .x = (uint16_t)x, .y = (uint16_t)y,
                             .expires = g.tick + DROP_LIFE, .loot = *loot};
}

// Morte por tiro ou mordida: o porão vira uma bag, cai a coroa, cai o saque que o barco
// carregava e o jogador renasce no porto com o barco inteiro.
// `killer` é o slot de quem atirou, -1 se ele saiu do jogo, ou
// KILLER_PREDATOR + tipo quando foi um bicho.
static void die(int slot, int killer) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    int at_x = p->x, at_y = p->y; // onde afundou (o barco vai para o porto logo abaixo)
    loot_t bag = {.kind = LOOT_BAG, .owner = (uint8_t)p->profile};
    int fish = 0;
    for (int i = 0; i < FISH_COUNT; i++) fish += bag.fish[i] = pr->hold[i];
    memset(pr->hold, 0, sizeof pr->hold);
    if (fish) drop_loot(p->x, p->y, &bag, p->ai);
    // Coroa só de gente: ela vale para a missão da sereia, que caça pessoas.
    if (!p->ai) drop_loot(p->x, p->y, &(loot_t){.kind = LOOT_CROWN, .owner = (uint8_t)p->profile}, 0);
    for (int i = 0; i < LOOT_SLOTS; i++) {
        if (pr->loot[i].kind != LOOT_NONE) drop_loot(p->x, p->y, &pr->loot[i], 0);
        pr->loot[i] = (loot_t){0};
    }

    pr->deaths++;
    pr->damage = 0;
    p->vel = 0;
    p->speed_q = 0;
    p->grabbed = 0;
    find_spawn(p);
    update_stats(p);
    save(p);
    send_event(slot, EV_DIED, (uint8_t)killer, (uint16_t)fish, 0);
    send_inventory(slot);
    if (p->ai) npc_died(slot, killer);
    else favor_poster_died(p->profile);

    if (killer >= 0 && killer < MAX_PLAYERS && g.players[killer].state == SLOT_PLAYING) {
        prof(&g.players[killer])->kills++;
        send_event(killer, EV_KILL, (uint8_t)slot, 0, 0);
        if (is_pirate(killer)) pirate_sank(killer, at_x, at_y); // o pirata vai pegar a bag
    }
    send_marks(-1);
}

static void hit(int target, shot_t *sh) {
    player_t *t = &g.players[target];
    profile_t *pr = prof(t);
    int dmg = sh->damage;
    int shooter = sh->owner < MAX_PLAYERS && g.players[sh->owner].state == SLOT_PLAYING ? sh->owner : -1;
    pr->damage = (uint16_t)(pr->damage + dmg > hp_max(t) ? hp_max(t) : pr->damage + dmg);
    if (sh->fx == FX_LEECH) leech(shooter, dmg);
    if (sh->fx == FX_GRAB) t->grabbed = GRAB_TICKS, t->vel = 0;
    if (sh->owner >= KILLER_BOSS && g.boss.kind) g.boss.dealt += dmg; // tiro de boss: conta para o golpe
    send_event(target, EV_HURT, sh->owner, (uint16_t)dmg, (uint32_t)hp(t));
    if (shooter >= 0) send_event(shooter, EV_HIT, (uint8_t)target, (uint16_t)dmg, (uint32_t)hp(t));
    // Vida 0 por tiro é morte (na costa continua sendo só avaria).
    if (hp(t) == 0) die(target, sh->owner >= KILLER_PREDATOR ? sh->owner : shooter);
}

// Passou por cima de uma bag ou coroa. A sua volta para você (os peixes
// voltam ao porão); a dos outros fica guardada no barco.
static void pick_up(int slot) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    for (int i = 0; i < MAX_DROPS; i++) {
        drop_t *d = &g.drops[i];
        if (!d->alive || d->x < p->x - 1 || d->x > p->x + 1 || d->y < p->y - 1 || d->y > p->y + 1) continue;
        int mine = !d->npc && d->loot.owner == p->profile;
        if (mine) {
            int fish = 0;
            for (int f = 0; f < FISH_COUNT; f++) fish += d->loot.fish[f];
            if (fish > p->capacity - hold_count(p)) {
                if (g.tick % 50 == 0) send_event(slot, EV_HOLD_FULL, FISH_NONE, 0, 0);
                continue;
            }
            for (int f = 0; f < FISH_COUNT; f++) pr->hold[f] += d->loot.fish[f];
        } else {
            int free_slot = -1;
            for (int l = 0; l < LOOT_SLOTS && free_slot < 0; l++)
                if (pr->loot[l].kind == LOOT_NONE) free_slot = l;
            if (free_slot < 0) {
                if (g.tick % 50 == 0) send_event(slot, EV_LOOT_FULL, FISH_NONE, 0, 0);
                continue;
            }
            pr->loot[free_slot] = d->loot;
            // Bag de NPC: passa a ser "de quem pegou", para não confundir
            // com o perfil de gente que tem o mesmo número.
            if (d->npc) pr->loot[free_slot].owner = (uint8_t)p->profile;
        }
        d->alive = 0;
        send_event(slot, EV_LOOT, d->loot.kind, mine, 0); // count 1 = era seu
        send_inventory(slot);
        send_marks(-1);
    }
}

static void update_drops(void) {
    int changed = 0;
    for (int i = 0; i < MAX_DROPS; i++) {
        if (g.drops[i].alive && g.drops[i].expires <= g.tick) g.drops[i].alive = 0, changed = 1;
    }
    if (changed) send_marks(-1);
}

static void boto_shot(int shooter); // na seção dos predadores

// Quanto o porto paga por bicho afundado (0 = não paga).
static uint32_t pred_bounty(uint8_t kind) {
    switch (kind) {
    case PRED_SHARK: return SHARK_BOUNTY_CENTS;
    case PRED_BARRACUDA: return BARRACUDA_BOUNTY_CENTS;
    case PRED_GATOR: return GATOR_BOUNTY_CENTS;
    case PRED_ORCA: return ORCA_BOUNTY_CENTS;
    default: return 0;
    }
}
static int in_event(uint8_t kind, int x, int y); // na seção dos eventos do mundo

// Tiro num bicho. Quem afunda um tubarão leva a recompensa; o prêmio do
// navio fantasma é dividido em update_world, por isso aqui só se anota o dano.
// Tiro em boto deixa os botos bravos com o atirador; matar um dá multa.
static void hit_predator(predator_t *pd, const shot_t *sh) {
    int shooter = g.players[sh->owner].state == SLOT_PLAYING ? sh->owner : -1;
    pd->hp = (int16_t)(pd->hp - sh->damage);
    if (sh->fx == FX_LEECH) leech(shooter, sh->damage);
    if (sh->fx == FX_GRAB) pd->grabbed = GRAB_TICKS;
    if (pd->kind == PRED_GHOST && shooter >= 0) g.ghost_dmg[shooter] += sh->damage;
    if (pd->kind == PRED_BOTO && shooter >= 0) boto_shot(shooter);
    // A orca vai atrás de quem atirou nela (se ainda não estiver fugindo).
    if (pd->kind == PRED_ORCA && shooter >= 0 && pd->mode != PMODE_FLEE) pd->target = (int8_t)shooter, pd->prey = -1;
    if (pd->hp > 0) {
        if (shooter >= 0) send_event(shooter, EV_PREDATOR_HIT, pd->kind, sh->damage, (uint32_t)pd->hp);
        return;
    }
    pd->alive = 0;
    if (shooter < 0) return;
    profile_t *pr = prof(&g.players[shooter]);
    uint32_t bounty = pred_bounty(pd->kind);
    if (bounty) {
        pr->money += bounty;
        send_event(shooter, EV_PREDATOR_KILL, pd->kind, 0, bounty);
        send_rank(-1);
    } else if (pd->kind == PRED_BOTO) {
        // A multa sai do que ele tem (não fica devendo). No EV_PREDATOR_KILL
        // do boto, `valor` é a multa e `quantidade` a reputação perdida.
        uint32_t fine = pr->money < BOTO_FINE_CENTS ? pr->money : BOTO_FINE_CENTS;
        pr->money -= fine;
        pr->reputation = (int16_t)(pr->reputation - BOTO_FINE_REP);
        send_event(shooter, EV_PREDATOR_KILL, pd->kind, BOTO_FINE_REP, fine);
        send_rank(-1);
    } else if (pd->kind == PRED_JELLY) {
        send_event(shooter, EV_PREDATOR_KILL, pd->kind, 0, 0);
    }
}

static int hit_boss(const shot_t *sh, int cx, int cy);

// O tiro anda uma célula por vez (até `speed` por tick), para não pular
// por cima de um barco. Some ao bater num barco, na terra ou no fim do alcance.
static void update_shots(void) {
    for (int i = 0; i < MAX_SHOTS; i++) {
        shot_t *sh = &g.shots[i];
        for (int step = 0; sh->alive && step < sh->speed; step++) {
            sh->x += sh->ux;
            sh->y += sh->uy;
            int cx = shot_cell(sh->x), cy = shot_cell(sh->y);
            if (!sh->left-- || !tile_is_sailable(tile(cx, cy))) { sh->alive = 0; break; }
            for (int t = 0; t < MAX_PLAYERS; t++) {
                const player_t *o = &g.players[t];
                // O barco ocupa 3 células na largura (o desenho tem até 7).
                if (t == sh->owner || o->state != SLOT_PLAYING || o->y != cy || o->x < cx - 1 || o->x > cx + 1) continue;
                if (!in_safe_zone(o->x, o->y)) hit(t, sh);
                sh->alive = 0;
                break;
            }
            // Tiro de bicho não acerta bicho nem boss.
            if (sh->alive && sh->owner < MAX_PLAYERS && hit_boss(sh, cx, cy)) { sh->alive = 0; break; }
            for (int k = 0; sh->alive && sh->owner < MAX_PLAYERS && k < MAX_PREDATORS; k++) {
                predator_t *pd = &g.predators[k];
                if (!pd->alive || pd->y != cy || pd->x < cx - 1 || pd->x > cx + 1) continue;
                hit_predator(pd, sh);
                sh->alive = 0;
            }
        }
    }
}

// --- predadores ---------------------------------------------------------------

// O tubarão, a água-viva e a orca não entram no raso; o navio fantasma e a
// barracuda vão em qualquer água; o jacaré não sai do raso e da água normal.
// Nenhum deles entra em zona segura. O boto vai em qualquer água, até no
// porto: ele não faz mal a ninguém.
static int pred_water(const predator_t *pd, int x, int y) {
    tile_t t = tile(x, y);
    if (pd->kind == PRED_BOTO) return tile_is_water(t);
    int ok;
    switch (pd->kind) {
    case PRED_GHOST:
    case PRED_BARRACUDA: ok = tile_is_water(t); break;
    case PRED_GATOR: ok = t == TILE_SHALLOW || t == TILE_WATER; break;
    default: ok = t == TILE_DEEP || t == TILE_WATER;
    }
    return ok && !in_safe_zone(x, y);
}

// Tem um bicho desse tipo a até `r` células do barco?
static int pred_near(const player_t *p, uint8_t kind, int r) {
    for (int i = 0; i < MAX_PREDATORS; i++) {
        const predator_t *pd = &g.predators[i];
        if (pd->alive && pd->kind == kind && iabs(pd->x - p->x) <= r && iabs(pd->y - p->y) <= r) return 1;
    }
    return 0;
}

// O boto ajuda quem não atirou em boto.
static int boto_helps(const player_t *p) {
    return p->boto_grudge <= g.tick && pred_near(p, PRED_BOTO, BOTO_HELP);
}

// Presa: barco no jogo, com menos de SHARK_WEAK_PCT da vida, fora da zona
// segura e sem boto por perto.
static int is_prey(const player_t *p) {
    return p->state == SLOT_PLAYING && hp(p) * 100 < hp_max(p) * SHARK_WEAK_PCT && !in_safe_zone(p->x, p->y) &&
           !pred_near(p, PRED_BOTO, BOTO_GUARD);
}

// Um passo de uma célula; na diagonal, desliza pela beira como o barco.
static int pred_step(predator_t *pd, int dx, int dy) {
    if (pd->grabbed) return 0; // preso pelo Tentáculo
    if (pred_water(pd, pd->x + dx, pd->y + dy)) return pd->x += dx, pd->y += dy, 1;
    if (dx && dy && pred_water(pd, pd->x + dx, pd->y)) return pd->x += dx, 1;
    if (dx && dy && pred_water(pd, pd->x, pd->y + dy)) return pd->y += dy, 1;
    return 0;
}

// Um bicho novo em (x, y), numa vaga livre. Devolve a vaga, ou -1.
static int spawn_pred(uint8_t kind, int x, int y) {
    for (int i = 0; i < MAX_PREDATORS; i++) {
        predator_t *pd = &g.predators[i];
        if (pd->alive) continue;
        *pd = (predator_t){.alive = 1, .kind = kind, .x = x, .y = y, .hp = (int16_t)pred_hp_max(kind),
                           .target = -1, .heading = (uint8_t)rnd_below(8), .prey = -1, .hx = x, .hy = y};
        return i;
    }
    return -1;
}

static int has_free_pred(void) {
    for (int i = 0; i < MAX_PREDATORS; i++)
        if (!g.predators[i].alive) return 1;
    return 0;
}

// Um tubarão novo na bolha do barco p. Devolve a vaga, ou -1.
static int spawn_shark(const player_t *p) {
    if (!has_free_pred()) return -1;
    for (int tries = 0; tries < 200; tries++) {
        int x, y;
        cell_near(p->x, p->y, &x, &y);
        if (tile(x, y) != TILE_DEEP || !far_from(x, y, PORT_X, PORT_Y, 50) || in_safe_zone(x, y)) continue;
        return spawn_pred(PRED_SHARK, x, y);
    }
    return -1;
}

// Um grupo de 2 ou 3 botos na bolha do barco p, em água normal ou rasa.
static void spawn_botos(const player_t *p) {
    for (int tries = 0; tries < 200; tries++) {
        int x, y;
        cell_near(p->x, p->y, &x, &y);
        tile_t t = tile(x, y);
        if (t != TILE_WATER && t != TILE_SHALLOW) continue;
        int n = 2 + (int)rnd_below(2);
        for (int k = 0; k < n; k++) spawn_pred(PRED_BOTO, x, y); // nascem juntos e se espalham nadando
        return;
    }
}

// Uma mancha de água-viva na bolha do barco p, em água funda, longe do porto.
// Todas boiam para o mesmo lado (`heading` igual).
static void spawn_jelly_bloom(const player_t *p) {
    for (int tries = 0; tries < 200; tries++) {
        int x, y;
        cell_near(p->x, p->y, &x, &y);
        if (tile(x, y) != TILE_DEEP || !far_from(x, y, PORT_X, PORT_Y, 80) || in_safe_zone(x, y)) continue;
        if (!far_from(x, y, p->x, p->y, VIEW_RADIUS + JELLY_BLOOM_R + 1)) continue; // nada nasce na tela
        int n = JELLY_BLOOM_MIN + (int)rnd_below(JELLY_BLOOM_MAX - JELLY_BLOOM_MIN + 1);
        uint8_t heading = (uint8_t)rnd_below(8);
        uint32_t expires = g.tick + JELLY_LIFE + rnd_below(60 * TICK_HZ);
        for (int k = 0; k < n * 3 && n > 0; k++) { // tenta 3x por água-viva achar água em volta
            int jx = x + (int)rnd_below(2 * JELLY_BLOOM_R + 1) - JELLY_BLOOM_R;
            int jy = y + (int)rnd_below(2 * JELLY_BLOOM_R + 1) - JELLY_BLOOM_R;
            tile_t t = tile(jx, jy);
            if ((t != TILE_DEEP && t != TILE_WATER) || in_safe_zone(jx, jy)) continue;
            int s = spawn_pred(PRED_JELLY, jx, jy);
            if (s < 0) return;
            g.predators[s].heading = heading, g.predators[s].expires = expires;
            n--;
        }
        return;
    }
}

// Um cardume de 4 a 6 barracudas na bolha do barco p (cell_near já sorteia fora da tela).
static void spawn_barracudas(const player_t *p) {
    for (int tries = 0; tries < 200; tries++) {
        int x, y;
        cell_near(p->x, p->y, &x, &y);
        if (!tile_is_water(tile(x, y)) || in_safe_zone(x, y) || !far_from(x, y, PORT_X, PORT_Y, 50)) continue;
        int n = 4 + (int)rnd_below(3);
        for (int k = 0; k < n; k++) spawn_pred(PRED_BARRACUDA, x, y); // nascem juntas e se espalham
        return;
    }
}

// Um jacaré na bolha do barco p, no raso. O lugar onde nasce
// é o lugar onde ele espera (hx, hy).
static void spawn_gator(const player_t *p) {
    for (int tries = 0; tries < 200; tries++) {
        int x, y;
        cell_near(p->x, p->y, &x, &y);
        if (tile(x, y) != TILE_SHALLOW || in_safe_zone(x, y) || !far_from(x, y, PORT_X, PORT_Y, 50)) continue;
        spawn_pred(PRED_GATOR, x, y);
        return;
    }
}

// Uma orca na bolha do barco p, em água funda.
static void spawn_orca(const player_t *p) {
    for (int tries = 0; tries < 200; tries++) {
        int x, y;
        cell_near(p->x, p->y, &x, &y);
        if (tile(x, y) != TILE_DEEP || in_safe_zone(x, y) || !far_from(x, y, PORT_X, PORT_Y, 80)) continue;
        spawn_pred(PRED_ORCA, x, y);
        return;
    }
}

// Mordida de tubarão, de jacaré ou de orca, ou queimadura de água-viva.
static void bite(int slot, const predator_t *pd, int damage) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    pr->damage = (uint16_t)(pr->damage + damage > hp_max(p) ? hp_max(p) : pr->damage + damage);
    update_stats(p);
    if (pd->summoned && g.boss.kind) g.boss.dealt += (uint32_t)damage;
    send_event(slot, EV_BITTEN, pd->kind, (uint16_t)damage, (uint32_t)hp(p));
    if (hp(p) == 0) die(slot, KILLER_PREDATOR + pd->kind);
}

// Alguém atirou num boto: os botos ficam bravos com ele, e os que estavam
// seguindo o barco dele fogem (`bite` serve de tempo de fuga no boto).
static void boto_shot(int shooter) {
    g.players[shooter].boto_grudge = g.tick + BOTO_GRUDGE;
    for (int i = 0; i < MAX_PREDATORS; i++) {
        predator_t *pd = &g.predators[i];
        if (pd->alive && pd->kind == PRED_BOTO && !far_from(pd->x, pd->y, g.players[shooter].x, g.players[shooter].y, BOTO_SENSE * 2))
            pd->target = (int8_t)shooter, pd->bite = BOTO_FLEE;
    }
}

// Boto: segue de perto o barco mais perto (que não atirou em boto), ou foge
// de quem atirou. Sem barco por perto, passeia.
static void update_boto(predator_t *pd) {
    int fleeing = pd->bite > 0;
    if (pd->target >= 0 && !fleeing) {
        const player_t *t = &g.players[pd->target];
        if (t->state != SLOT_PLAYING || t->boto_grudge > g.tick || far_from(t->x, t->y, pd->x, pd->y, BOTO_SENSE * 2))
            pd->target = -1;
    }
    if (pd->target >= 0 && fleeing && g.players[pd->target].state != SLOT_PLAYING) pd->target = -1;
    if (pd->target < 0 && g.tick % TICK_HZ == 0) {
        int64_t best = BOTO_SENSE * BOTO_SENSE + 1;
        for (int t = 0; t < MAX_PLAYERS; t++) {
            const player_t *p = &g.players[t];
            int dx = p->x - pd->x, dy = p->y - pd->y;
            if (p->state == SLOT_PLAYING && p->boto_grudge <= g.tick && dist2(dx, dy) < best)
                best = dist2(dx, dy), pd->target = (int8_t)t;
        }
    }
    const player_t *boat = pd->target >= 0 ? &g.players[pd->target] : 0;
    pd->move_budget += fleeing ? BOTO_SPEED + 2 : BOTO_SPEED;
    while (pd->move_budget >= 10) {
        pd->move_budget -= 10;
        int dx = boat ? (boat->x > pd->x) - (boat->x < pd->x) : 0, dy = boat ? (boat->y > pd->y) - (boat->y < pd->y) : 0;
        if (boat && fleeing) {
            if (!pred_step(pd, -dx, -dy)) pred_step(pd, DIR_X[pd->heading], DIR_Y[pd->heading]);
        } else if (boat && far_from(boat->x, boat->y, pd->x, pd->y, BOTO_KEEP + 1)) {
            pred_step(pd, dx, dy);
        } else if (rnd_below(3) == 0 && !pred_step(pd, DIR_X[pd->heading], DIR_Y[pd->heading])) {
            pd->heading = (uint8_t)rnd_below(8); // brincando em volta do barco, ou passeando
        } else if (rnd_below(8) == 0) {
            pd->heading = (uint8_t)rnd_below(8);
        }
    }
}

// Água-viva: boia, queima quem encosta e some no fim da mancha.
static void update_jelly(predator_t *pd, int i) {
    if (pd->expires && g.tick >= pd->expires) { pd->alive = 0; return; }
    // Boia junto com a mancha. Na tempestade, vai com o vento.
    if ((g.tick + (uint32_t)i) % JELLY_DRIFT_EVERY == 0) {
        int dx = DIR_X[pd->heading], dy = DIR_Y[pd->heading];
        if (in_event(WORLD_STORM, pd->x, pd->y)) dx = g.event.dx, dy = g.event.dy;
        pred_step(pd, dx, dy);
    }
    if (pd->bite) return;
    for (int t = 0; t < MAX_PLAYERS; t++) {
        const player_t *p = &g.players[t];
        if (p->state != SLOT_PLAYING || hp(p) == 0 || in_safe_zone(p->x, p->y)) continue;
        if (iabs(p->x - pd->x) > 1 || iabs(p->y - pd->y) > 1) continue;
        pd->bite = JELLY_STING_EVERY;
        bite(t, pd, JELLY_STING);
        return;
    }
}

// Um passo de uma célula na direção de (x, y).
static int pred_step_to(predator_t *pd, int x, int y) {
    return pred_step(pd, (x > pd->x) - (x < pd->x), (y > pd->y) - (y < pd->y));
}

// Colado no barco (a até 1 célula)?
static int touching(const predator_t *pd, const player_t *p) {
    return iabs(p->x - pd->x) <= 1 && iabs(p->y - pd->y) <= 1;
}

// Passeia: segue o rumo e às vezes (ou quando bate na beira) muda.
static void pred_wander(predator_t *pd) {
    if (!pred_step(pd, DIR_X[pd->heading], DIR_Y[pd->heading]) || rnd_below(10) == 0)
        pd->heading = (uint8_t)rnd_below(8);
}

// Barco que pode levar ataque: jogando, com vida e fora da zona segura.
static int attackable(const player_t *p) {
    return p->state == SLOT_PLAYING && hp(p) > 0 && !in_safe_zone(p->x, p->y);
}

// Tira um peixe do porão do barco: uma espécie sorteada entre as que ele
// tem. Devolve a espécie, ou -1 se o porão está vazio.
static int steal_fish(player_t *p) {
    profile_t *pr = prof(p);
    int have = hold_count(p);
    if (have == 0) return -1;
    int k = (int)rnd_below((uint32_t)have); // sorteio pelo número de peixes: a espécie que tem mais sai mais
    for (int sp = 0; sp < FISH_COUNT; sp++) {
        if (k < pr->hold[sp]) { pr->hold[sp]--; return sp; }
        k -= pr->hold[sp];
    }
    return -1;
}

// Barracuda: vai atrás do barco mais perto que tem peixe no porão, rouba um
// peixe a cada BARRACUDA_STEAL_EVERY e, satisfeita, só passeia até sumir.
static void update_barracuda(predator_t *pd) {
    int full = pd->stolen >= BARRACUDA_FULL;
    if (pd->target >= 0) {
        const player_t *t = &g.players[pd->target];
        if (full || !attackable(t) || hold_count(t) == 0 || far_from(t->x, t->y, pd->x, pd->y, BARRACUDA_SENSE * 2))
            pd->target = -1;
    }
    if (pd->target < 0 && !full && g.tick % TICK_HZ == 0) {
        int64_t best = BARRACUDA_SENSE * BARRACUDA_SENSE + 1;
        for (int t = 0; t < MAX_PLAYERS; t++) {
            const player_t *p = &g.players[t];
            int dx = p->x - pd->x, dy = p->y - pd->y;
            if (attackable(p) && hold_count(p) > 0 && dist2(dx, dy) < best) best = dist2(dx, dy), pd->target = (int8_t)t;
        }
    }
    player_t *boat = pd->target >= 0 ? &g.players[pd->target] : 0;
    pd->move_budget += boat ? BARRACUDA_SPEED : BARRACUDA_SPEED_WANDER;
    while (pd->move_budget >= 10) {
        pd->move_budget -= 10;
        if (!boat) pred_wander(pd);
        else if (touching(pd, boat)) {
            // Colada no barco: rodeia ele, para o cardume não virar uma pilha só.
            if (rnd_below(2) == 0) pred_step(pd, (int)rnd_below(3) - 1, (int)rnd_below(3) - 1);
        } else pred_step_to(pd, boat->x, boat->y);
    }
    if (boat && !pd->bite && touching(pd, boat)) {
        int sp = steal_fish(boat);
        if (sp < 0) return;
        pd->bite = BARRACUDA_STEAL_EVERY;
        pd->stolen++;
        send_event(pd->target, EV_FISH_STOLEN, (uint8_t)sp, 1, PRED_BARRACUDA);
    }
}

// Jacaré: parado no lugar dele, dá o bote no barco que chegar perto, morde
// uma vez e volta devagar para o lugar.
static void update_gator(predator_t *pd) {
    if (pd->mode == PMODE_REST) {
        if (pd->bite || g.tick % 2) return; // descansando, ou olha só a cada 2 ticks
        for (int t = 0; t < MAX_PLAYERS; t++) {
            const player_t *p = &g.players[t];
            if (!attackable(p) || cheb(p->x - pd->x, p->y - pd->y) > GATOR_LUNGE_R) continue;
            pd->mode = PMODE_LUNGE, pd->target = (int8_t)t, pd->expires = g.tick + GATOR_LUNGE_TIME;
            pd->move_budget = 10; // o bote começa já neste tick
            break;
        }
        if (pd->mode == PMODE_REST) return;
    }
    if (pd->mode == PMODE_LUNGE) {
        player_t *boat = &g.players[pd->target];
        if (!attackable(boat) || g.tick >= pd->expires) {
            pd->mode = PMODE_HOME, pd->target = -1, pd->bite = GATOR_REST; // errou o bote
            return;
        }
        pd->move_budget += GATOR_LUNGE_SPEED;
        while (pd->move_budget >= 10 && !touching(pd, boat)) {
            pd->move_budget -= 10;
            if (!pred_step_to(pd, boat->x, boat->y)) break; // o barco foi para o fundo: o jacaré não vai
        }
        if (touching(pd, boat)) {
            bite(pd->target, pd, GATOR_BITE);
            pd->mode = PMODE_HOME, pd->target = -1, pd->bite = GATOR_REST, pd->move_budget = 0;
        }
        return;
    }
    // Voltando para casa. Se não consegue (preso na beira), espera ali mesmo.
    pd->move_budget += GATOR_SPEED_HOME;
    while (pd->move_budget >= 10) {
        pd->move_budget -= 10;
        if ((pd->x == pd->hx && pd->y == pd->hy) || !pred_step_to(pd, pd->hx, pd->hy)) {
            pd->hx = pd->x, pd->hy = pd->y, pd->mode = PMODE_REST, pd->move_budget = 0;
            break;
        }
    }
}

// Orca: caça o tubarão mais perto; sem tubarão, o barco mais perto. Ferida,
// foge do barco mais perto e não ataca mais.
static void update_orca(predator_t *pd) {
    if (pd->mode != PMODE_FLEE && pd->hp * 100 < ORCA_HP * ORCA_FLEE_PCT) pd->mode = PMODE_FLEE, pd->prey = -1;
    // O alvo de agora ainda vale?
    if (pd->prey >= 0) {
        const predator_t *s = &g.predators[pd->prey];
        if (!s->alive || s->kind != PRED_SHARK || far_from(s->x, s->y, pd->x, pd->y, ORCA_SENSE * 2)) pd->prey = -1;
    }
    if (pd->target >= 0) {
        const player_t *t = &g.players[pd->target];
        if (!attackable(t) || far_from(t->x, t->y, pd->x, pd->y, ORCA_SENSE * 2)) pd->target = -1;
    }
    // Procura uma vez por segundo: primeiro tubarão, depois barco. Fugindo,
    // o "alvo" é o barco mais perto, para fugir dele.
    if (pd->prey < 0 && pd->target < 0 && g.tick % TICK_HZ == 0) {
        int64_t best = ORCA_SENSE * ORCA_SENSE + 1;
        if (pd->mode != PMODE_FLEE) {
            for (int i = 0; i < MAX_PREDATORS; i++) {
                const predator_t *s = &g.predators[i];
                int dx = s->x - pd->x, dy = s->y - pd->y;
                if (s->alive && s->kind == PRED_SHARK && dist2(dx, dy) < best) best = dist2(dx, dy), pd->prey = (int16_t)i;
            }
        }
        if (pd->prey < 0) {
            best = ORCA_SENSE * ORCA_SENSE + 1;
            for (int t = 0; t < MAX_PLAYERS; t++) {
                const player_t *p = &g.players[t];
                int dx = p->x - pd->x, dy = p->y - pd->y;
                if (attackable(p) && hp(p) * 100 < hp_max(p) * ORCA_PREY_PCT && dist2(dx, dy) < best)
                    best = dist2(dx, dy), pd->target = (int8_t)t;
            }
        }
    }
    predator_t *shark = pd->prey >= 0 ? &g.predators[pd->prey] : 0;
    player_t *boat = !shark && pd->target >= 0 ? &g.players[pd->target] : 0;
    int tx = shark ? shark->x : boat ? boat->x : 0, ty = shark ? shark->y : boat ? boat->y : 0;
    int chasing = shark || boat;
    pd->move_budget += chasing ? ORCA_SPEED : SHARK_SPEED_WANDER;
    while (pd->move_budget >= 10) {
        pd->move_budget -= 10;
        if (!chasing) pred_wander(pd);
        else if (pd->mode == PMODE_FLEE) {
            if (!pred_step(pd, (pd->x > tx) - (pd->x < tx), (pd->y > ty) - (pd->y < ty))) pred_wander(pd);
        } else if (iabs(tx - pd->x) > 1 || iabs(ty - pd->y) > 1) pred_step_to(pd, tx, ty);
    }
    if (pd->mode == PMODE_FLEE || pd->bite || !chasing || iabs(tx - pd->x) > 1 || iabs(ty - pd->y) > 1) return;
    pd->bite = ORCA_BITE_EVERY;
    if (shark) {
        shark->hp = (int16_t)(shark->hp - ORCA_SHARK_BITE);
        if (shark->hp <= 0) shark->alive = 0, pd->prey = -1;
    } else {
        bite(pd->target, pd, ORCA_BITE);
    }
}

// Navio fantasma: chega perto do barco mais próximo (forte ou fraco) e atira.
static void update_ghost(predator_t *pd) {
    if (pd->target >= 0) {
        const player_t *t = &g.players[pd->target];
        if (t->state != SLOT_PLAYING || in_safe_zone(t->x, t->y) || far_from(t->x, t->y, pd->x, pd->y, GHOST_SENSE * 2))
            pd->target = -1;
    }
    if (pd->target < 0 && g.tick % TICK_HZ == 0) {
        int64_t best = GHOST_SENSE * GHOST_SENSE + 1;
        for (int t = 0; t < MAX_PLAYERS; t++) {
            const player_t *p = &g.players[t];
            int dx = p->x - pd->x, dy = p->y - pd->y;
            if (p->state == SLOT_PLAYING && !in_safe_zone(p->x, p->y) && dist2(dx, dy) < best)
                best = dist2(dx, dy), pd->target = (int8_t)t;
        }
    }
    const player_t *prey = pd->target >= 0 ? &g.players[pd->target] : 0;
    pd->move_budget += GHOST_SPEED;
    while (pd->move_budget >= 10) {
        pd->move_budget -= 10;
        if (prey && far_from(prey->x, prey->y, pd->x, pd->y, GHOST_KEEP)) {
            pred_step(pd, (prey->x > pd->x) - (prey->x < pd->x), (prey->y > pd->y) - (prey->y < pd->y));
        } else if (!prey && (!pred_step(pd, DIR_X[pd->heading], DIR_Y[pd->heading]) || rnd_below(10) == 0)) {
            pd->heading = (uint8_t)rnd_below(8);
        }
    }
    // `bite` serve de recarga do canhão.
    if (prey && !pd->bite && !far_from(prey->x, prey->y, pd->x, pd->y, GHOST_RANGE + 1)) {
        if (spawn_shot(KILLER_PREDATOR + PRED_GHOST, pd->x, pd->y, prey->x, prey->y, GHOST_SHOT_SPEED, GHOST_RANGE + 2,
                       GHOST_DAMAGE, FX_NONE))
            pd->bite = GHOST_RELOAD;
    }
}

static void update_predators(void) {
    for (int i = 0; i < MAX_PREDATORS; i++) {
        predator_t *pd = &g.predators[i];
        if (!pd->alive) continue;
        if (pd->bite) pd->bite--;
        if (pd->grabbed) pd->grabbed--;
        if (pd->kind == PRED_GHOST) { update_ghost(pd); continue; }
        // Ficou longe de todo mundo: some, e a vaga nasce de novo perto de alguém.
        if (g.tick % TICK_HZ == 0 && far_from_boats(pd->x, pd->y)) { pd->alive = 0; continue; }
        if (pd->kind == PRED_BOTO) { update_boto(pd); continue; }
        if (pd->kind == PRED_JELLY) { update_jelly(pd, i); continue; }
        if (pd->kind == PRED_BARRACUDA) { update_barracuda(pd); continue; }
        if (pd->kind == PRED_GATOR) { update_gator(pd); continue; }
        if (pd->kind == PRED_ORCA) { update_orca(pd); continue; }
        // A presa escapa se consertou o barco, entrou na zona segura ou fugiu longe.
        if (pd->target >= 0) {
            const player_t *t = &g.players[pd->target];
            if (!is_prey(t) || far_from(t->x, t->y, pd->x, pd->y, SHARK_SENSE * 2)) pd->target = -1;
        }
        // Sem presa, procura uma vez por segundo: o barco fraco mais perto.
        if (pd->target < 0 && g.tick % TICK_HZ == 0) {
            int64_t best = SHARK_SENSE * SHARK_SENSE + 1;
            for (int t = 0; t < MAX_PLAYERS; t++) {
                const player_t *p = &g.players[t];
                int dx = p->x - pd->x, dy = p->y - pd->y;
                if (is_prey(p) && dist2(dx, dy) < best) best = dist2(dx, dy), pd->target = (int8_t)t;
            }
        }
        const player_t *prey = pd->target >= 0 ? &g.players[pd->target] : 0;
        pd->move_budget += prey ? SHARK_SPEED_CHASE : SHARK_SPEED_WANDER;
        while (pd->move_budget >= 10) {
            pd->move_budget -= 10;
            if (prey) {
                int dx = (prey->x > pd->x) - (prey->x < pd->x), dy = (prey->y > pd->y) - (prey->y < pd->y);
                if (iabs(prey->x - pd->x) <= 1 && iabs(prey->y - pd->y) <= 1) break; // já está colado
                pred_step(pd, dx, dy);
            } else if (!pred_step(pd, DIR_X[pd->heading], DIR_Y[pd->heading]) || rnd_below(10) == 0) {
                pd->heading = (uint8_t)rnd_below(8); // bateu na beira ou cansou: muda de rumo
            }
        }
        if (prey && !pd->bite && iabs(prey->x - pd->x) <= 1 && iabs(prey->y - pd->y) <= 1) {
            pd->bite = SHARK_BITE_EVERY;
            bite(pd->target, pd, SHARK_BITE);
        }
    }
    // A cada SHARK_RESPAWN, cada barco com menos bichos na bolha do que o
    // bioma dele pede ganha mais: um tubarão (BIOME_SHARKS), um grupo de
    // botos (BIOME_BOTOS), uma mancha de água-viva (BIOME_JELLY_BLOOMS), um
    // cardume de barracuda, um jacaré e uma orca.
    if (g.tick >= g.next_shark) {
        g.next_shark = g.tick + SHARK_RESPAWN;
        for (int t = 0; t < MAX_PLAYERS; t++) {
            const player_t *p = &g.players[t];
            if (!is_human(p)) continue;
            int n[PRED_KINDS] = {0};
            for (int i = 0; i < MAX_PREDATORS; i++) {
                const predator_t *pd = &g.predators[i];
                if (pd->alive && pd->kind < PRED_KINDS && in_bubble(p, pd->x, pd->y)) n[pd->kind]++;
            }
            uint8_t biome = biome_at(p->x, p->y);
            if (n[PRED_SHARK] < BIOME_SHARKS[biome]) spawn_shark(p);
            if (n[PRED_BOTO] + 2 <= BIOME_BOTOS[biome]) spawn_botos(p);
            if (n[PRED_JELLY] < BIOME_JELLY_BLOOMS[biome] * JELLY_BLOOM_MIN) spawn_jelly_bloom(p);
            if (n[PRED_BARRACUDA] < BIOME_BARRACUDA_SCHOOLS[biome] * 4) spawn_barracudas(p);
            if (n[PRED_GATOR] < BIOME_GATORS[biome]) spawn_gator(p);
            if (n[PRED_ORCA] < BIOME_ORCAS[biome]) spawn_orca(p);
        }
    }
}

// --- eventos do mundo ----------------------------------------------------------

static void event_all(uint8_t kind, uint8_t species, uint16_t count, uint32_t value) {
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (g.players[i].state == SLOT_PLAYING) send_event(i, kind, species, count, value);
}

// A célula está dentro do evento `kind`? Zona segura nunca está.
// Catálogo novo nos mascates de todas as vilas: épicos de qualquer tipo
// (menos as armas dos bosses), com encanto +1 ou +2.
static void new_village_catalog(village_t *v) {
    for (int k = 0; k < PEDDLER_ITEMS; k++) {
        uint8_t base = (uint8_t)(1 + rnd_below(ITEM_DROP_COUNT - 1));
        v->offer[k] = item_in_rarity(base, RARITY_EPIC, RARITY_EPIC, rnd());
        v->offer_enchant[k] = (uint8_t)(1 + rnd_below(2));
    }
    // Encomenda: uma espécie que não está saturada no balcão da vila.
    uint8_t fresh[FISH_COUNT], n = 0;
    for (int sp = 0; sp < FISH_COUNT; sp++)
        if (price_cents(&v->market, sp) * 100 >= (uint32_t)SPECIES[sp].price_cents * QUEST_FRESH_PCT) fresh[n++] = (uint8_t)sp;
    uint8_t sp = n ? fresh[rnd_below(n)] : (uint8_t)rnd_below(FISH_COUNT);
    int count = QUEST_VALUE / (int)SPECIES[sp].price_cents;
    v->quest_species = sp;
    v->quest_count = (uint8_t)(count < QUEST_MIN ? QUEST_MIN : count > QUEST_MAX ? QUEST_MAX : count);
    memset(v->quest_done, 0, sizeof v->quest_done);
}

static void new_catalog(void) {
    for (int i = 0; i < g.village_count; i++) new_village_catalog(&g.villages[i]);
    g.catalog_ends = g.tick + CATALOG_TIME;
}

static void update_catalog(void) {
    if (g.tick < g.catalog_ends) return;
    new_catalog();
    event_all(EV_CATALOG, FISH_NONE, CATALOG_TIME / TICK_HZ / 60, 0); // count = minutos até a próxima
    send_catalogs();
}

static int in_event(uint8_t kind, int x, int y) {
    if (g.event.kind != kind || in_safe_zone(x, y)) return 0;
    int dx = x - g.event.x, dy = y - g.event.y;
    return dist2(dx, dy) <= g.event.r * g.event.r;
}

// Um lugar no mar aberto, longe do porto, com o tile pedido no centro.
static int event_spot(int deep_only, int *ox, int *oy) {
    for (int tries = 0; tries < 500; tries++) {
        int x, y;
        random_cell(&x, &y);
        tile_t t = tile(x, y);
        if (deep_only ? t != TILE_DEEP : !tile_is_water(t)) continue;
        if (!far_from(x, y, PORT_X, PORT_Y, EVENT_MIN_DIST) || in_safe_zone(x, y)) continue;
        *ox = x, *oy = y;
        return 1;
    }
    return 0;
}

// Maré de lulas: cardumes de lula-gigante aparecem juntos em água funda, e a
// região fica com o estoque cheio.
static void squid_tide(void) {
    int r = g.event.r;
    for (int i = 0, made = 0; i < 300 && made < SQUID_SCHOOLS; i++) {
        int x = g.event.x + (int)rnd_below((uint32_t)(2 * r + 1)) - r;
        int y = g.event.y + (int)rnd_below((uint32_t)(2 * r + 1)) - r;
        if (!in_event(WORLD_SQUID, x, y) || tile(x, y) != TILE_DEEP) continue;
        g.schools[made++] = (school_t){.alive = 1, .x = (uint16_t)x, .y = (uint16_t)y, .r = (uint8_t)(3 + rnd_below(3)),
                                       .species = FISH_LULA, .expires = g.event.ends};
        stock_cell_t *c = stock_find(x, y, 0);
        if (c) c->stock = STOCK_MAX;
    }
    send_marks(-1);
}

// O navio fantasma ocupa uma vaga livre em `predators`. -1 se não tem vaga.
static int spawn_ghost(int x, int y) {
    for (int i = 0; i < MAX_PREDATORS; i++) {
        predator_t *pd = &g.predators[i];
        if (pd->alive) continue;
        *pd = (predator_t){.alive = 1, .kind = PRED_GHOST, .x = x, .y = y, .hp = GHOST_HP,
                           .target = -1, .heading = (uint8_t)rnd_below(8)};
        memset(g.ghost_dmg, 0, sizeof g.ghost_dmg);
        return i;
    }
    return -1;
}

static void start_event(uint8_t kind) {
    int x, y;
    if (!event_spot(kind == WORLD_SQUID, &x, &y)) { g.next_event = g.tick + EVENT_GAP; return; }
    if (kind == WORLD_GHOST && (g.ghost = spawn_ghost(x, y)) < 0) { g.next_event = g.tick + EVENT_GAP; return; }
    int dir = (int)rnd_below(8);
    g.event = (world_event_t){
        .kind = kind,
        .x = x,
        .y = y,
        .r = kind == WORLD_STORM ? STORM_R : kind == WORLD_SQUID ? SQUID_R : GHOST_R,
        .dx = DIR_X[dir],
        .dy = DIR_Y[dir],
        .ends = g.tick + (kind == WORLD_STORM ? STORM_TIME : kind == WORLD_SQUID ? SQUID_TIME : GHOST_TIME),
    };
    if (kind == WORLD_SQUID) squid_tide();
    // `count` = segundos que dura, `value` = onde (x nos 16 bits de baixo, y nos de cima).
    event_all(EV_WORLD_START, kind, (uint16_t)((g.event.ends - g.tick) / TICK_HZ), (uint32_t)x | (uint32_t)y << 16);
}

static void end_event(void) {
    uint8_t kind = g.event.kind;
    // Acabou o tempo: o navio fantasma some na neblina.
    if (kind == WORLD_GHOST && g.ghost >= 0) g.predators[g.ghost].alive = 0;
    g.ghost = -1;
    g.event = (world_event_t){0};
    g.next_event = g.tick + EVENT_GAP + rnd_below(EVENT_GAP);
    event_all(EV_WORLD_END, kind, 0, 0);
}

// Afundaram o navio fantasma: $300 divididos pelo dano de cada um, e todo
// mundo que acertou ganha um baú.
static void ghost_sunk(void) {
    uint32_t total = 0;
    for (int i = 0; i < MAX_PLAYERS; i++) total += g.ghost_dmg[i];
    for (int i = 0; i < MAX_PLAYERS && total; i++) {
        if (!g.ghost_dmg[i] || g.players[i].state != SLOT_PLAYING) continue;
        uint32_t share = (uint32_t)((uint64_t)GHOST_BOUNTY_CENTS * g.ghost_dmg[i] / total);
        profile_t *pr = prof(&g.players[i]);
        pr->money += share;
        save(&g.players[i]);
        send_event(i, EV_PREDATOR_KILL, PRED_GHOST, g.ghost_dmg[i], share);
        give_random_item(i);
    }
    g.ghost = -1; // já afundou: end_event não precisa sumir com ele
    end_event();
    send_rank(-1);
}

static void update_world(void) {
    if (g.event.kind && g.tick >= g.event.ends) end_event();
    if (g.event.kind == WORLD_GHOST && !g.predators[g.ghost].alive) ghost_sunk();
    if (!g.event.kind && g.tick >= g.next_event) start_event((uint8_t)(WORLD_STORM + rnd_below(3)));
    // O anúncio do navio fantasma acompanha o navio.
    if (g.event.kind == WORLD_GHOST) g.event.x = g.predators[g.ghost].x, g.event.y = g.predators[g.ghost].y;
    // A tempestade anda com o vento, sem sair do mapa.
    if (g.event.kind == WORLD_STORM && g.tick % STORM_DRIFT_EVERY == 0) {
        int nx = g.event.x + g.event.dx, ny = g.event.y + g.event.dy;
        if (nx < 0 || nx >= MAP_W) g.event.dx = (int8_t)-g.event.dx, nx = g.event.x;
        if (ny < 0 || ny >= MAP_H) g.event.dy = (int8_t)-g.event.dy, ny = g.event.y;
        g.event.x = nx;
        g.event.y = ny;
    }
}

// Barco dentro da tempestade: o vento empurra e as ondas castigam o casco.
// Como bater na costa, isso só avaria o barco, não afunda.
static void storm(int slot) {
    player_t *p = &g.players[slot];
    if (g.tick % STORM_PUSH_EVERY == 0) {
        int nx = p->x + g.event.dx, ny = p->y + g.event.dy;
        if (tile_is_sailable(tile(nx, ny))) p->x = nx, p->y = ny, p->px += g.event.dx * 256, p->py += g.event.dy * 256;
    }
    if (g.tick % STORM_HURT_EVERY == 0 && hp(p) > 0) {
        prof(p)->damage++;
        update_stats(p);
        if (hp(p) == 0) send_event(slot, EV_BROKEN, FISH_NONE, 0, 0);
    }
}

// --- clima ----------------------------------------------------------------------

// Na hora marcada o clima muda: do limpo para chuva ou neblina (meio a meio)
// e de volta para o limpo. Todo mundo fica sabendo pelo EV_WEATHER.
static void update_weather(void) {
    weather_t *w = &g.weather;
    if (g.tick < w->ends) return;
    if (w->kind == WEATHER_CLEAR) {
        w->kind = (uint8_t)(WEATHER_RAIN + rnd_below(2));
        w->ends = g.tick + WEATHER_TIME + rnd_below(WEATHER_TIME);
    } else {
        w->kind = WEATHER_CLEAR;
        w->ends = g.tick + WEATHER_GAP + rnd_below(WEATHER_GAP);
    }
    event_all(EV_WEATHER, w->kind, (uint16_t)((w->ends - g.tick) / TICK_HZ), 0);
}

// --- bosses -------------------------------------------------------------------
//
// Desde a v1.3 cada boss tem uma lista de golpes (BOSS_MOVES). Um golpe passa
// por quatro etapas:
//   APPROACH: chega perto do alvo (só a investida precisa; no máximo 4 s);
//   WARN:     avisa onde vai bater (o cliente desenha), e dá para desviar;
//   HIT:      bate;
//   REST:     descansa (30% menos na fase 2, abaixo de metade da vida).
// Quem escolhe o golpe é um bandido (brain.c), um por tipo de boss, que lembra
// de uma aparição para a outra. A recompensa de um golpe é o dano que ele deu
// (x10) menos o dano que o boss levou do começo do golpe até o fim do
// descanso. Contra quem luta de longe, ele aprende a usar o que alcança longe;
// contra quem chega perto, o que pega de perto. O último golpe da lista só
// entra na fase 2.

typedef struct {
    uint8_t move; // BMOVE_*
    uint8_t warn; // ticks de aviso
    uint8_t hit;  // ticks batendo
    uint8_t rest; // ticks descansando depois
} boss_move_t;

static const struct {
    uint8_t count;
    boss_move_t m[BOSS_MOVES_MAX];
} BOSS_MOVES[BOSS_COUNT] = {
    [BOSS_MEGALODON] = {3, {{BMOVE_CHARGE, 5, 20, 30}, {BMOVE_DIVE, 20, 1, 40}, {BMOVE_FRENZY, 5, 60, 40}}},
    [BOSS_KRAKEN] = {4, {{BMOVE_GRAB, 8, 5, 25}, {BMOVE_DASH, 8, 5, 35}, {BMOVE_INK, 6, 5, 30}, {BMOVE_WHIRL, 6, 40, 50}}},
    [BOSS_CTHULHU] = {3, {{BMOVE_RING, 5, 5, 45}, {BMOVE_CALL, 10, 1, 60}, {BMOVE_GAZE, 10, 3, 45}}},
};

// 16 direções a cada 22,5 graus, com comprimento ~8 (para mirar tiros sem seno).
static const int8_t DIR16_X[16] = {8, 7, 6, 3, 0, -3, -6, -7, -8, -7, -6, -3, 0, 3, 6, 7};
static const int8_t DIR16_Y[16] = {0, 3, 6, 7, 8, 7, 6, 3, 0, -3, -6, -7, -8, -7, -6, -3};
// 12 direções a cada 30 graus, para o anel de tinta.
static const int8_t DIR12_X[12] = {8, 7, 4, 0, -4, -7, -8, -7, -4, 0, 4, 7};
static const int8_t DIR12_Y[12] = {0, 4, 7, 8, 7, 4, 0, -4, -7, -8, -7, -4};

// O Megalodon e o Kraken só nadam no fundo; nenhum boss entra em zona segura.
static int boss_water(int x, int y) {
    tile_t t = tile(x, y);
    int ok = g.boss.kind == BOSS_CTHULHU ? tile_is_water(t) : t == TILE_DEEP;
    return ok && !in_safe_zone(x, y);
}

static int boss_step(int dx, int dy) {
    boss_t *b = &g.boss;
    if (b->grabbed) return 0;
    if (boss_water(b->x + dx, b->y + dy)) return b->x += dx, b->y += dy, 1;
    if (dx && dy && boss_water(b->x + dx, b->y)) return b->x += dx, 1;
    if (dx && dy && boss_water(b->x, b->y + dy)) return b->y += dy, 1;
    return 0;
}

// Anda `speed` células por segundo até (tx, ty). Devolve 1 se chegou (a 1 célula).
static int boss_go(int tx, int ty, int speed) {
    boss_t *b = &g.boss;
    b->move_budget += speed;
    while (b->move_budget >= 10) {
        b->move_budget -= 10;
        if (iabs(tx - b->x) <= 1 && iabs(ty - b->y) <= 1) return 1;
        if (!boss_step((tx > b->x) - (tx < b->x), (ty > b->y) - (ty < b->y))) return 0;
    }
    return iabs(tx - b->x) <= 1 && iabs(ty - b->y) <= 1;
}

// Anda atrás do barco, ou passeando se não tem.
static void boss_swim(const player_t *prey, int speed) {
    boss_t *b = &g.boss;
    if (prey) { boss_go(prey->x, prey->y, speed); return; }
    b->move_budget += speed;
    while (b->move_budget >= 10) {
        b->move_budget -= 10;
        if (!boss_step(DIR_X[b->heading], DIR_Y[b->heading]) || rnd_below(10) == 0) b->heading = (uint8_t)rnd_below(8);
    }
}

// Dano do boss num barco. Igual tiro: com vida 0, afunda. Conta para o golpe.
static void boss_hurt(int slot, int dmg) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    int before = hp(p);
    pr->damage = (uint16_t)(pr->damage + dmg > hp_max(p) ? hp_max(p) : pr->damage + dmg);
    update_stats(p);
    g.boss.dealt += before - hp(p);
    send_event(slot, EV_HURT, (uint8_t)(KILLER_BOSS + g.boss.kind), (uint16_t)dmg, (uint32_t)hp(p));
    if (hp(p) == 0) die(slot, KILLER_BOSS + g.boss.kind);
}

// Barco que o boss pode atacar: jogando e fora da zona segura.
static int boss_can_hit(const player_t *p) { return p->state == SLOT_PLAYING && !in_safe_zone(p->x, p->y); }

// O barco mais perto, fora da zona segura, até `range` células. -1 se nenhum.
static int boss_nearest(int range) {
    int64_t best = (int64_t)range * range + 1;
    int found = -1;
    for (int t = 0; t < MAX_PLAYERS; t++) {
        const player_t *p = &g.players[t];
        int dx = p->x - g.boss.x, dy = p->y - g.boss.y;
        if (boss_can_hit(p) && dist2(dx, dy) < best) best = dist2(dx, dy), found = t;
    }
    return found;
}

// Bate em todo barco a até `r` células de (x, y), uma vez por golpe (hitmask).
static void boss_hurt_around(int x, int y, int r, int dmg) {
    for (int t = 0; t < MAX_PLAYERS; t++) {
        player_t *p = &g.players[t];
        if (!boss_can_hit(p) || g.boss.hitmask[t] || dist2(p->x - x, p->y - y) > (int64_t)r * r) continue;
        g.boss.hitmask[t] = 1;
        boss_hurt(t, dmg);
    }
}

// Ponto a `len` células do boss na direção de (tx, ty).
static void boss_aim(int tx, int ty, int len, int32_t *ox, int32_t *oy) {
    const boss_t *b = &g.boss;
    int dx = tx - b->x, dy = ty - b->y;
    uint32_t d = isqrt((uint32_t)(dx * dx + dy * dy));
    if (d == 0) dx = 1, dy = 0, d = 1;
    *ox = b->x + dx * len / (int)d;
    *oy = b->y + dy * len / (int)d;
}

// (px, py) está a até r células do segmento (ax, ay)-(bx, by)? Acha o ponto do
// segmento mais perto (a + v * t, com t de 0 a 1 em "len2-ésimos") e mede.
static int near_segment(int px, int py, int ax, int ay, int bx, int by, int r) {
    int64_t vx = bx - ax, vy = by - ay;
    int64_t len2 = vx * vx + vy * vy, t = len2 ? (px - ax) * vx + (py - ay) * vy : 0;
    if (t < 0) t = 0;
    if (t > len2) t = len2;
    int64_t cx = ax + (len2 ? vx * t / len2 : 0), cy = ay + (len2 ? vy * t / len2 : 0);
    return dist2((int)(px - cx), (int)(py - cy)) <= (int64_t)r * r;
}

// Golpe `i` da lista do boss de agora.
static const boss_move_t *boss_move(int i) { return &BOSS_MOVES[g.boss.kind].m[i]; }

// Escolhe o próximo golpe (o bandido do tipo de boss) e começa.
static void boss_start_move(void) {
    boss_t *b = &g.boss;
    int n = BOSS_MOVES[b->kind].count - (b->phase == 2 ? 0 : 1); // o último só na fase 2
    brain_t *br = &g.boss_brain[b->kind];
    int pick = brain_choose_n(br, n);
    if (b->move_count && pick == b->slot && b->repeats >= BOSS_MAX_REPEAT) {
        // Já usou duas vezes seguidas: vai o golpe que está há mais tempo parado.
        int other = -1;
        for (int i = 0; i < n; i++)
            if (i != pick && (other < 0 || br->last[i] < br->last[other])) other = i;
        if (other >= 0) pick = other, br->current = (uint8_t)other, br->last[other] = br->round;
    }
    b->repeats = (uint8_t)(b->move_count && pick == b->slot ? b->repeats + 1 : 1);
    b->move_count++;
    b->slot = (uint8_t)pick;
    b->move = boss_move(b->slot)->move;
    b->stage = BSTAGE_APPROACH;
    b->timer = BOSS_APPROACH_MAX;
    b->dealt = b->taken = 0;
    memset(b->hitmask, 0, sizeof b->hitmask);
}

// Chegou a hora de avisar: trava o ponto do golpe (tx, ty).
static void boss_warn(const player_t *prey) {
    boss_t *b = &g.boss;
    b->stage = BSTAGE_WARN;
    b->timer = boss_move(b->slot)->warn;
    switch (b->move) {
    case BMOVE_CHARGE:
    case BMOVE_DIVE: b->tx = prey->x, b->ty = prey->y; break;
    case BMOVE_DASH: boss_aim(prey->x, prey->y, KRAKEN_DASH_LEN, &b->tx, &b->ty); break;
    case BMOVE_GAZE: boss_aim(prey->x, prey->y, CTHULHU_GAZE_LEN, &b->tx, &b->ty); break;
    default: b->tx = b->x, b->ty = b->y; break; // golpes em volta dele
    }
}

// O primeiro tick batendo: o que acontece de uma vez.
static void boss_hit_start(void) {
    boss_t *b = &g.boss;
    switch (b->move) {
    case BMOVE_DIVE: {
        // Sai embaixo do círculo (se for fundo), e quem está nele leva a mordida.
        int nx = b->tx, ny = b->ty;
        if (boss_water(nx, ny)) b->x = nx, b->y = ny;
        boss_hurt_around(b->tx, b->ty, MEGA_DIVE_R, MEGA_DIVE_DAMAGE);
        break;
    }
    case BMOVE_GRAB: {
        // Os tentáculos agarram os 3 barcos mais perto (até 12 células): tiram
        // vida, prendem por 2 s e puxam o barco para perto dele.
        for (int arm = 0; arm < KRAKEN_ARMS; arm++) {
            int64_t best = KRAKEN_REACH * KRAKEN_REACH + 1;
            int slot = -1;
            for (int t = 0; t < MAX_PLAYERS; t++) {
                const player_t *p = &g.players[t];
                int dx = p->x - b->x, dy = p->y - b->y;
                if (boss_can_hit(p) && !b->hitmask[t] && dist2(dx, dy) < best) best = dist2(dx, dy), slot = t;
            }
            if (slot < 0) break;
            b->hitmask[slot] = 1;
            player_t *p = &g.players[slot];
            for (int i = 0; i < KRAKEN_PULL; i++) {
                int nx = p->x + ((b->x > p->x) - (b->x < p->x)), ny = p->y + ((b->y > p->y) - (b->y < p->y));
                if (iabs(nx - b->x) <= 1 && iabs(ny - b->y) <= 1) break; // já está colado nele
                if (tile_is_sailable(tile(nx, ny))) p->x = nx, p->y = ny;
            }
            p->grabbed = GRAB_TICKS;
            p->vel = 0;
            boss_hurt(slot, KRAKEN_DAMAGE);
        }
        break;
    }
    case BMOVE_INK:
        for (int d = 0; d < KRAKEN_INK_SHOTS; d++)
            spawn_shot(KILLER_BOSS + BOSS_KRAKEN, b->x, b->y, b->x + DIR12_X[d], b->y + DIR12_Y[d], KRAKEN_INK_SPEED,
                       KRAKEN_INK_RANGE, KRAKEN_INK_DAMAGE, FX_NONE);
        break;
    case BMOVE_RING:
        // 8 tiros a cada 45 graus; cada anel gira 22,5 graus em relação ao anterior,
        // então o buraco seguro muda de lugar.
        for (int d = 0; d < 8; d++) {
            int i = (d * 2 + b->spin) % 16;
            spawn_shot(KILLER_BOSS + BOSS_CTHULHU, b->x, b->y, b->x + DIR16_X[i], b->y + DIR16_Y[i], CTHULHU_RING_SPEED,
                       CTHULHU_RING_RANGE, CTHULHU_RING_DAMAGE, FX_NONE);
        }
        b->spin ^= 1;
        break;
    case BMOVE_CALL:
        if (b->target >= 0)
            for (int i = 0; i < CTHULHU_CALL_SHARKS; i++) {
                int s = spawn_shark(&g.players[b->target]);
                if (s >= 0) g.predators[s].summoned = 1; // a mordida dele conta para o Cthulhu
            }
        break;
    case BMOVE_GAZE:
        for (int t = 0; t < MAX_PLAYERS; t++) {
            const player_t *p = &g.players[t];
            if (boss_can_hit(p) && near_segment(p->x, p->y, b->x, b->y, b->tx, b->ty, 1)) {
                b->hitmask[t] = 1;
                boss_hurt(t, CTHULHU_GAZE_DAMAGE);
            }
        }
        break;
    }
}

// Cada tick batendo: os golpes que duram (investida, dash, frenesi, redemoinho).
static void boss_hit_tick(const player_t *prey, int elapsed) {
    boss_t *b = &g.boss;
    switch (b->move) {
    case BMOVE_CHARGE:
        // Corre até o ponto avisado. Morde quem estiver colado, uma vez.
        if (boss_go(b->tx, b->ty, MEGA_CHARGE_SPEED)) b->timer = 1;
        boss_hurt_around(b->x, b->y, BOSSES[b->kind].r, MEGA_BITE);
        break;
    case BMOVE_DASH:
        // 2 células por tick em linha reta; quem estiver no caminho leva o dano.
        for (int i = 0; i < 2; i++) {
            if (b->x == b->tx && b->y == b->ty) break;
            int sx = (b->tx > b->x) - (b->tx < b->x), sy = (b->ty > b->y) - (b->ty < b->y);
            if (!boss_step(sx, sy)) { b->timer = 1; break; }
            boss_hurt_around(b->x, b->y, BOSSES[b->kind].r + 1, KRAKEN_DASH_DAMAGE);
        }
        break;
    case BMOVE_FRENZY:
        if (prey) boss_go(prey->x, prey->y, MEGA_FRENZY_SPEED);
        if (elapsed % MEGA_FRENZY_EVERY == 0) {
            memset(b->hitmask, 0, sizeof b->hitmask); // morde de novo a cada 1,5 s
            boss_hurt_around(b->x, b->y, BOSSES[b->kind].r, MEGA_FRENZY_BITE);
        }
        break;
    case BMOVE_WHIRL:
        if (elapsed % KRAKEN_WHIRL_EVERY) break;
        for (int t = 0; t < MAX_PLAYERS; t++) {
            player_t *p = &g.players[t];
            if (!boss_can_hit(p) || far_from(p->x, p->y, b->x, b->y, KRAKEN_WHIRL_R)) continue;
            int nx = p->x + ((b->x > p->x) - (b->x < p->x)), ny = p->y + ((b->y > p->y) - (b->y < p->y));
            if ((iabs(nx - b->x) > 1 || iabs(ny - b->y) > 1) && tile_is_sailable(tile(nx, ny))) p->x = nx, p->y = ny;
            p->vel = 0;
            boss_hurt(t, KRAKEN_WHIRL_DAMAGE);
        }
        break;
    }
}

// Fim do descanso: o golpe rendeu (dano dado x10) - (dano levado).
static void boss_end_move(void) {
    boss_t *b = &g.boss;
    brain_reward(&g.boss_brain[b->kind], b->dealt * BOSS_REWARD_DEALT - b->taken * BOSS_REWARD_TAKEN);
    b->stage = BSTAGE_NONE;
    b->move = BMOVE_NONE;
}

static void update_boss_moves(void) {
    boss_t *b = &g.boss;
    if (b->target >= 0) {
        const player_t *t = &g.players[b->target];
        if (!boss_can_hit(t) || far_from(t->x, t->y, b->x, b->y, BOSS_SENSE * 2)) b->target = -1;
    }
    if (b->target < 0 && g.tick % TICK_HZ == 0) b->target = (int8_t)boss_nearest(BOSS_SENSE);
    const player_t *prey = b->target >= 0 ? &g.players[b->target] : 0;
    b->phase = b->hp * 2 < b->hp_max ? 2 : 1;
    int speed = b->kind == BOSS_MEGALODON ? MEGA_SPEED : b->kind == BOSS_CTHULHU ? CTHULHU_SPEED : 0;

    switch (b->stage) {
    case BSTAGE_NONE:
        boss_swim(prey, speed);
        if (prey) boss_start_move();
        break;
    case BSTAGE_APPROACH:
        if (!prey) { b->stage = BSTAGE_NONE, b->move = BMOVE_NONE; break; } // perdeu o alvo: desiste (sem nota)
        boss_swim(prey, speed);
        if (--b->timer == 0 || b->move != BMOVE_CHARGE ||
            !far_from(prey->x, prey->y, b->x, b->y, MEGA_CHARGE_FROM))
            boss_warn(prey);
        break;
    case BSTAGE_WARN:
        // Parado, avisando. No mergulho, o círculo segue o barco até travar.
        if (b->move == BMOVE_DIVE && prey && b->timer > MEGA_DIVE_LOCK) b->tx = prey->x, b->ty = prey->y;
        if (--b->timer) break;
        b->stage = BSTAGE_HIT;
        b->timer = boss_move(b->slot)->hit;
        boss_hit_start();
        break;
    case BSTAGE_HIT: {
        int elapsed = boss_move(b->slot)->hit - b->timer;
        boss_hit_tick(prey, elapsed);
        if (--b->timer) break;
        b->stage = BSTAGE_REST;
        int rest = boss_move(b->slot)->rest;
        b->timer = (uint8_t)(b->phase == 2 ? rest * BOSS_PHASE2_REST_PCT / 100 : rest);
        break;
    }
    case BSTAGE_REST:
        boss_swim(prey, speed);
        if (--b->timer == 0) boss_end_move();
        break;
    }
}

// Loucura do Cthulhu: barco perto dele (e fora da zona segura) tem o leme invertido.
static int is_mad(const player_t *p) {
    return g.boss.kind == BOSS_CTHULHU && !far_from(p->x, p->y, g.boss.x, g.boss.y, CTHULHU_MADNESS_R) &&
           !in_safe_zone(p->x, p->y);
}

// Qual boss vem: Megalodon 45%, Kraken 35%, Cthulhu 20% (o mais raro e mais forte).
static uint8_t pick_boss(void) {
    uint32_t r = rnd_below(100);
    return r < 45 ? BOSS_MEGALODON : r < 80 ? BOSS_KRAKEN : BOSS_CTHULHU;
}

// Lugar para o boss nascer: água do tipo que ele gosta, longe do porto.
static int boss_spot(int *ox, int *oy) {
    for (int tries = 0; tries < 1000; tries++) {
        int x, y;
        random_cell(&x, &y);
        if (!boss_water(x, y) || !far_from(x, y, PORT_X, PORT_Y, BOSS_MIN_DIST)) continue;
        *ox = x, *oy = y;
        return 1;
    }
    return 0;
}

static void start_boss(uint8_t kind) {
    uint8_t online = 0;
    for (int i = 0; i < MAX_PLAYERS; i++) online += is_human(&g.players[i]);
    g.next_boss = g.tick + BOSS_GAP + rnd_below(BOSS_GAP);
    if (!online) { g.next_boss = g.tick + 60 * TICK_HZ; return; } // ninguém para enfrentar: espera
    g.boss = (boss_t){.kind = kind, .target = -1};
    int x, y;
    if (!boss_spot(&x, &y)) { g.boss.kind = BOSS_NONE; return; }
    const boss_info_t *info = &BOSSES[kind];
    g.boss.x = x;
    g.boss.y = y;
    g.boss.hp = g.boss.hp_max = (int16_t)(info->hp_base + info->hp_per_player * online);
    g.boss.heading = (uint8_t)rnd_below(8);
    g.boss.ends = g.tick + BOSS_TIME;
    event_all(EV_BOSS_START, kind, BOSS_TIME / TICK_HZ, (uint32_t)x | (uint32_t)y << 16);
}

// Prêmio: o dinheiro é dividido pelo dano. A arma única vai para quem mais
// bateu (com a bolsa cheia, passa para o seguinte). Quem deu pelo menos 10%
// do dano ganha um baú.
static void boss_killed(void) {
    boss_t *b = &g.boss;
    const boss_info_t *info = &BOSSES[b->kind];
    uint32_t total = 0;
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (g.players[i].state == SLOT_PLAYING) total += b->dmg[i];
    int mvp = -1;
    uint8_t got[MAX_PLAYERS] = {0}; // já tentou dar a arma para ele
    item_t weapon = item_new(info->weapon, rnd());
    while (total) {
        int best = -1;
        for (int i = 0; i < MAX_PLAYERS; i++)
            if (g.players[i].state == SLOT_PLAYING && b->dmg[i] && !got[i] && (best < 0 || b->dmg[i] > b->dmg[best]))
                best = i;
        if (best < 0) break;
        got[best] = 1;
        if (bag_add(prof(&g.players[best]), weapon) < 0) {
            send_event(best, EV_BAG_FULL, FISH_NONE, 0, 0);
            continue;
        }
        mvp = best;
        send_event(best, EV_ITEM, weapon.base, item_info(weapon).rarity, 0);
        break;
    }
    for (int i = 0; i < MAX_PLAYERS && total; i++) {
        if (!b->dmg[i] || g.players[i].state != SLOT_PLAYING) continue;
        uint32_t share = (uint32_t)((uint64_t)info->bounty_cents * b->dmg[i] / total);
        profile_t *pr = prof(&g.players[i]);
        pr->money += share;
        send_event(i, EV_BOSS_REWARD, b->kind, b->dmg[i], share);
        if (i != mvp && (uint32_t)b->dmg[i] * 100 >= total * BOSS_HELPER_PCT) give_random_item(i);
        if (i == mvp) send_inventory(i);
        save(&g.players[i]);
    }
    // `count` 1 = afundou; `value` = slot de quem levou a arma + 1 (0 = ninguém).
    event_all(EV_BOSS_END, b->kind, 1, (uint32_t)(mvp + 1));
    g.boss = (boss_t){0};
    send_rank(-1);
}

// Tiro de jogador passando por (cx, cy): acerta se cair dentro do corpo do boss.
static int hit_boss(const shot_t *sh, int cx, int cy) {
    boss_t *b = &g.boss;
    if (!b->kind || b->hp <= 0) return 0;
    if (b->move == BMOVE_DIVE && b->stage == BSTAGE_WARN) return 0; // mergulhado: o tiro passa por cima
    int r = BOSSES[b->kind].r, dx = cx - b->x, dy = cy - b->y;
    if (dist2(dx, dy) > r * r) return 0;
    int shooter = g.players[sh->owner].state == SLOT_PLAYING ? sh->owner : -1;
    int dmg = sh->damage < b->hp ? sh->damage : b->hp;
    b->hp = (int16_t)(b->hp - dmg);
    b->taken += dmg;
    if (shooter >= 0) {
        b->dmg[shooter] = (uint16_t)(b->dmg[shooter] + dmg);
        send_event(shooter, EV_BOSS_HIT, b->kind, (uint16_t)dmg, (uint32_t)b->hp);
    }
    if (sh->fx == FX_LEECH) leech(shooter, dmg);
    if (sh->fx == FX_GRAB) b->grabbed = GRAB_TICKS;
    return 1;
}

static void update_boss(void) {
    boss_t *b = &g.boss;
    if (!b->kind) {
        if (g.tick >= g.next_boss) start_boss(pick_boss());
        return;
    }
    if (b->hp <= 0) { boss_killed(); return; }
    if (g.tick >= b->ends) { // ninguém afundou: volta para o fundo
        event_all(EV_BOSS_END, b->kind, 0, 0);
        g.boss = (boss_t){0};
        return;
    }
    if (b->grabbed) b->grabbed--;
    update_boss_moves();
}

static void update_player(int slot) {
    player_t *p = &g.players[slot];
    // Alguém pôs o barco noutra célula (cais, reboque, nascer...): a posição
    // contínua vai para o meio dela.
    if (p->px >> 8 != p->x || p->py >> 8 != p->y) p->px = p->x * 256 + 128, p->py = p->y * 256 + 128;
    // Leme e acelerador. Teclado: segurando uma direção, a proa vira para ela
    // e o barco acelera; soltou, desliza. C_STEER: acelerador e leme direto.
    // Louco pelo Cthulhu: o leme responde ao contrário.
    int mad = is_mad(p);
    if (p->steer_mode) {
        steer_rudder(p, mad ? -p->rudder : p->rudder);
        accelerate(p, p->throttle);
    } else {
        int want = mad ? dir_index(-p->dx, -p->dy) : dir_index(p->dx, p->dy);
        if (want >= 0) steer_to(p, want);
        accelerate(p, want >= 0 ? 127 : 0);
    }
    if (p->grabbed) p->grabbed--, p->speed_q = 0; // preso pelo Tentáculo: vira, mas não anda
    if (p->speed_q > JELLY_SLOW * SPEED_Q && pred_near(p, PRED_JELLY, 1)) p->speed_q = JELLY_SLOW * SPEED_Q; // no meio das águas-vivas
    p->vel = (uint8_t)(p->speed_q / SPEED_Q);
    if (p->reload) p->reload--;
    // Anda speed_q / 16 células/s, em passos de até meia célula.
    int dist = p->speed_q * 256 / SPEED_Q / TICK_HZ, moved = 0; // em 1/256 de célula neste tick
    int cs = cos_q14(p->angle), sn = sin_q14(p->angle);
    for (int left = dist; left > 0;) {
        int d = left > 128 ? 128 : left;
        left -= d;
        if (!try_move(p, cs * d / 16384, sn * d / 16384)) {
            crash(slot);
            break;
        }
        moved += d;
        p->blocked = 0;
    }
    p->x = p->px >> 8, p->y = p->py >> 8;
    int in_storm = in_event(WORLD_STORM, p->x, p->y);
    if (in_storm) storm(slot);
    prof(p)->x = (uint16_t)p->x;
    prof(p)->y = (uint16_t)p->y;
    prof(p)->map_version = MAP_VERSION;
    if (!p->ai) pick_up(slot); // NPC não recolhe bag nem coroa
    else if (is_pirate(slot)) pirate_pick_up(slot); // o pirata recolhe, e fica com os peixes

    // Produção = % a mais na chance de pescar. +50 de produção: 6% vira 9%.
    int production = p->stats[STAT_PRODUCTION] > -100 ? p->stats[STAT_PRODUCTION] : -100;
    uint32_t passive = (uint32_t)(PASSIVE_CATCH_PCT * 10 * (100 + production) / 100);
    uint32_t school = (uint32_t)(SCHOOL_CATCH_PCT * 10 * (100 + production) / 100);
    if (in_storm) passive = passive * STORM_CATCH_PCT / 100, school = school * STORM_CATCH_PCT / 100;
    if (g.weather.kind == WEATHER_RAIN) passive = passive * RAIN_CATCH_PCT / 100, school = school * RAIN_CATCH_PCT / 100;
    if (boto_helps(p)) passive = passive * BOTO_CATCH_PCT / 100; // os botos cercam o peixe
    if (is_pirate(slot)) passive = school = 0; // pirata não pesca: o porão dele é só de saque
    // Uma chance de pescar a cada célula andada, como quando o barco pulava de célula em célula.
    p->fish_dist = (uint16_t)(p->fish_dist + moved);
    for (; p->fish_dist >= 256; p->fish_dist -= 256) {
        if (!chance_permille(with_stock(passive, p->x, p->y))) continue;
        uint8_t sp = fish_roll(tile(p->x, p->y), biome_at(p->x, p->y), rnd());
        if (sp != FISH_NONE) add_fish(slot, sp, 1);
    }
    for (int i = 0; i < MAX_SCHOOLS; i++) {
        const school_t *s = &g.schools[i];
        int dx = p->x - s->x, dy = p->y - s->y;
        if (s->alive && dist2(dx, dy) <= s->r * s->r && chance_permille(with_stock(school, p->x, p->y)))
            add_fish(slot, s->species, 1 + (int)rnd_below(3));
    }
}

static void update_schools(void) {
    for (int i = 0; i < MAX_SCHOOLS; i++) {
        school_t *s = &g.schools[i];
        // O cardume vai embora no fim da vida ou quando a região fica sem peixe.
        // Também some quando fica longe de todos os barcos, para nascer perto de alguém.
        if (s->alive && (s->expires <= g.tick || stock_get(s->x, s->y) < SCHOOL_MIN_STOCK)) s->alive = 0;
        if (s->alive && g.tick % TICK_HZ == 0 && far_from_boats(s->x, s->y)) s->alive = 0;
    }
    // Completa a bolha de cada barco até a meta do bioma dele. Nada de cardume
    // colado no porto: precisa sair para buscar. E ele nasce mais onde tem
    // mais peixe: numa região com 40% do estoque, só 40% das tentativas valem.
    int free_i = 0;
    for (int t = 0; t < MAX_PLAYERS; t++) {
        const player_t *p = &g.players[t];
        if (!is_human(p)) continue;
        int have = 0, want = SCHOOLS_PER_BOAT * BIOME_SCHOOL_PCT[biome_at(p->x, p->y)] / 100;
        for (int i = 0; i < MAX_SCHOOLS; i++) have += g.schools[i].alive && in_bubble(p, g.schools[i].x, g.schools[i].y);
        for (int attempts = 300; have < want && attempts > 0; attempts--) {
            while (free_i < MAX_SCHOOLS && g.schools[free_i].alive) free_i++;
            if (free_i == MAX_SCHOOLS) break; // sem vaga
            int x, y;
            cell_near(p->x, p->y, &x, &y);
            int dx = x - PORT_X, dy = y - PORT_Y;
            tile_t t = tile(x, y);
            if (!tile_is_water(t) || dist2(dx, dy) < 30 * 30) continue;
            if (rnd_below(STOCK_MAX) >= (uint32_t)stock_get(x, y)) continue;
            g.schools[free_i] = (school_t){
                .alive = 1,
                .x = (uint16_t)x,
                .y = (uint16_t)y,
                .r = (uint8_t)(2 + rnd_below(4)),
                .species = fish_roll(t, biome_at(x, y), rnd()),
                .expires = g.tick + 600 + rnd_below(1200), // 1 a 3 minutos
            };
            have++;
        }
    }
    // Cardumes migram devagar.
    if (g.tick % 20 != 0) return;
    for (int i = 0; i < MAX_SCHOOLS; i++) {
        school_t *s = &g.schools[i];
        int nx = s->x + (int)rnd_below(3) - 1, ny = s->y + (int)rnd_below(3) - 1;
        if (s->alive && tile_is_water(tile(nx, ny))) {
            s->x = (uint16_t)nx;
            s->y = (uint16_t)ny;
        }
    }
}

// Crescimento logístico: devagar com pouco peixe (poucos para se reproduzir),
// rápido no meio e devagar de novo perto do máximo. O +1 garante que até uma
// região vazia volta.
// A tabela é refeita só com as regiões que ainda não encheram: as cheias
// saem, e assim ela não cresce à toa.
static void regen_stock(void) {
    static stock_cell_t old[STOCK_SLOTS];
    memcpy(old, g.stock, sizeof old);
    memset(g.stock, 0, sizeof g.stock);
    g.stock_used = 0;
    for (int i = 0; i < STOCK_SLOTS; i++) {
        if (!old[i].used) continue;
        int s = old[i].stock;
        s += 1 + s * (STOCK_MAX - s) / STOCK_GROWTH;
        if (s >= STOCK_MAX) continue;
        stock_cell_t *c = stock_slot(old[i].rx, old[i].ry, 1);
        if (c) c->stock = (uint8_t)s;
    }
}

static int valid_name(const uint8_t *name, size_t len) {
    if (len < 1 || len > NAME_MAX_LEN) return 0;
    int letters = 0;
    for (size_t i = 0; i < len; i++) {
        if (name[i] < 32 || name[i] == 127) return 0;
        letters += name[i] != ' ';
    }
    return letters > 0;
}

static int valid_password(const uint8_t *pass, size_t len) {
    if (len < PASSWORD_MIN_LEN || len > PASSWORD_MAX_LEN) return 0;
    for (size_t i = 0; i < len; i++)
        if (pass[i] < 32 || pass[i] > 126) return 0;
    return 1;
}

static void join(int slot, const uint8_t *data, size_t len) {
    if (len < 2 || data[0] != PROTOCOL_VERSION) { send_error(slot, ERR_VERSION); return; }
    size_t name_len = data[1];
    if (len < 2 + name_len || !valid_name(data + 2, name_len)) { send_error(slot, ERR_BAD_NAME); return; }
    char name[NAME_MAX_LEN + 1];
    memcpy(name, data + 2, name_len);
    name[name_len] = 0;

    const uint8_t *pass = data + 2 + name_len + 1;
    size_t pass_len = len > 2 + name_len ? data[2 + name_len] : 0;
    if (len < 3 + name_len + pass_len || !valid_password(pass, pass_len)) {
        send_error(slot, ERR_BAD_PASSWORD);
        return;
    }

    int index = -1, free_index = -1;
    for (int i = 0; i < MAX_PROFILES; i++) {
        if (!g.profiles[i].used) {
            if (free_index < 0) free_index = i;
        } else if (same_name(g.profiles[i].name, name)) {
            index = i;
            break;
        }
    }
    uint8_t hash[PASSWORD_HASH_LEN];
    if (index >= 0) {
        // Perfil existe: a senha precisa bater. Confere antes de dizer se
        // está online, para quem não sabe a senha não descobrir nada.
        profile_t *pr = &g.profiles[index];
        if (!password_hash(pass, pass_len, pr->salt, hash) || !password_equal(hash, pr->pass_hash)) {
            send_error(slot, ERR_WRONG_PASSWORD);
            return;
        }
        if (profile_online(index)) { send_error(slot, ERR_NAME_ONLINE); return; }
    } else {
        // Nome novo: cria o perfil com esta senha.
        if (free_index < 0) { send_error(slot, ERR_FULL); return; }
        profile_t pr = {.used = 1};
        memcpy(pr.name, name, name_len + 1);
        password_random(pr.salt, PASSWORD_SALT_LEN);
        if (!password_hash(pass, pass_len, pr.salt, pr.pass_hash)) { send_error(slot, ERR_BAD_PASSWORD); return; }
        item_t rod;
        do rod = item_new(ITEM_VARA, rnd());
        while (item_info(rod).rarity != RARITY_COMMON);
        pr.bag[0] = rod;
        pr.equipped[EQUIP_TOOL] = 1;
        index = free_index;
        g.profiles[index] = pr;
        storage_save(index, &g.profiles[index]);
    }
    player_t *p = &g.players[slot];
    *p = (player_t){
        .state = SLOT_PLAYING,
        .profile = index,
        .color = (uint8_t)rnd_below(6),
    };
    update_stats(p);
    // Volta para onde parou, se ainda for água; senão nasce perto do porto.
    // Quem parou num mapa antigo (map_version diferente) volta para o porto:
    // o (x, y) salvo era de outro mapa.
    const profile_t *pr = &g.profiles[index];
    if (pr->map_version == MAP_VERSION && (pr->x || pr->y) && tile_is_sailable(tile(pr->x, pr->y))) {
        p->x = pr->x;
        p->y = pr->y;
    } else {
        find_spawn(p);
    }

    writer_t w = writer(out, sizeof out);
    put_u8(&w, S_WELCOME);
    put_u8(&w, (uint8_t)slot);
    put_u32(&w, g.seed);
    put_u32(&w, MAP_W); // 65536 não cabe num u16
    put_u32(&w, MAP_H);
    put_u8(&w, TICK_HZ);
    put_u8(&w, PROBE_COUNT);
    for (int i = 0; i < PROBE_COUNT; i++) {
        put_u16(&w, (uint16_t)(PORT_RX + PROBES[i][0]));
        put_u16(&w, (uint16_t)(PORT_RY + PROBES[i][1]));
        put_u32(&w, g.probe_sum[i]);
    }
    send_w(slot, &w);

    // Apresenta todo mundo para o novo jogador e o novo jogador para todo mundo.
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (g.players[i].state != SLOT_PLAYING) continue;
        w = writer(out, sizeof out);
        write_player_info(&w, i);
        send_w(slot, &w);
        if (i != slot) {
            w = writer(out, sizeof out);
            write_player_info(&w, slot);
            send_w(i, &w);
        }
    }
    struct_resolve_near(p->x, p->y);
    send_prices(slot); // depois de descobrir as vilas em volta: o balcão mais perto pode ser uma delas
    send_marks(slot);
    send_waypoints(slot);
    send_favors(slot);
    send_inventory(slot);
    send_boat(slot);
    send_rank(-1);
    send_event(slot, EV_WELCOME, FISH_NONE, 0, 0);
}

// Um cais na costa: célula de água com terra colada (a ilha) e pelo menos 5
// das 8 vizinhas com água, para o barco conseguir encostar.
static int is_coast(int x, int y) {
    if (!tile_is_water(tile(x, y))) return 0;
    int land = 0, water = 0;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            if (!dx && !dy) continue;
            tile_t t = tile(x + dx, y + dy);
            land += t == TILE_SAND || t == TILE_GRASS;
            water += tile_is_water(t);
        }
    return land && water >= 5;
}

// --- estruturas ---------------------------------------------------------------

// A pedra da sereia: água em volta (5x5) para dar para chegar.
static int mermaid_spot(int x, int y) {
    for (int dy = -2; dy <= 2; dy++)
        for (int dx = -2; dx <= 2; dx++)
            if (!tile_is_water(tile(x + dx, y + dy))) return 0;
    return 1;
}

// Cais de vila: na costa e longe do forte do armeiro.
static int village_spot(int x, int y) {
    const safe_zone_t *a = &g.safe_zones[ZONE_ARMORY];
    return is_coast(x, y) && (a->r <= 0 || far_from(x, y, a->x, a->y, ARMORY_SPACING));
}

// Sorteia (pela semente) até achar um lugar bom perto do centro da região.
static int find_spot(int rx, int ry, uint32_t salt, int (*good)(int, int), int *ox, int *oy) {
    for (int i = 0; i < 200; i++) {
        uint32_t h = world_hash(rx * 256 + i, ry, g.seed ^ salt);
        int x = rx * REGION_CELLS + (int)(h % (2 * STRUCT_SEARCH + 1)) - STRUCT_SEARCH;
        int y = ry * REGION_CELLS + (int)((h >> 16) % (2 * STRUCT_SEARCH + 1)) - STRUCT_SEARCH;
        if (good(x, y)) { *ox = x, *oy = y; return 1; }
    }
    return 0;
}

// Gaveta da região na tabela (hash com sondagem linear): a da região, ou a
// vazia onde ela entraria.
static structure_t *struct_slot(int rx, int ry) {
    for (uint32_t i = world_hash(rx, ry, 0x57A7) & (STRUCT_SLOTS - 1);; i = (i + 1) & (STRUCT_SLOTS - 1)) {
        structure_t *s = &g.structures[i];
        if (!s->used || (s->rx == rx && s->ry == ry)) return s;
    }
}

// Região já descoberta? NULL se ainda não.
static const structure_t *struct_get(int rx, int ry) {
    const structure_t *s = struct_slot(rx, ry);
    return s->used ? s : 0;
}

// Descobre o que tem na região (só na primeira vez). Quando a tabela enche,
// tudo recomeça: as estruturas voltam iguais (vêm da semente), só as vilas
// ganham catálogo e encomenda novos.
static void struct_resolve(int rx, int ry) {
    if (rx < 0 || ry < 0 || rx >= REGIONS_W || ry >= REGIONS_H) return;
    structure_t *s = struct_slot(rx, ry);
    if (s->used) return;
    if (g.struct_used >= STRUCT_SLOTS / 2 || g.village_count >= MAX_VILLAGES) {
        memset(g.structures, 0, sizeof g.structures);
        g.struct_used = g.village_count = 0;
        s = struct_slot(rx, ry);
    }
    *s = (structure_t){.rx = (int16_t)rx, .ry = (int16_t)ry, .used = 1, .kind = STRUCT_NONE, .village = -1};
    g.struct_used++;
    if (rx == PORT_RX && ry == PORT_RY) return; // a região do porto já tem o porto
    biome_t b = world_region_biome(rx, ry, g.seed);
    uint32_t h = world_hash(rx, ry, g.seed ^ 0x57A0C);
    int x, y;
    if ((b == BIOME_ISLANDS || b == BIOME_MANGROVE) && h % VILLAGE_CHANCE == 0 &&
        find_spot(rx, ry, 0x7111A, village_spot, &x, &y)) {
        village_t *v = &g.villages[g.village_count];
        *v = (village_t){.x = x, .y = y, .fav = (uint8_t)((h >> 8) % FISH_COUNT)};
        market_init(&v->market, x, y, b);
        new_village_catalog(v);
        s->kind = STRUCT_VILLAGE, s->x = x, s->y = y, s->village = (int16_t)g.village_count++;
    } else if (b == BIOME_REEF && h % MERMAID_CHANCE == 0 && find_spot(rx, ry, 0x5E7EA, mermaid_spot, &x, &y)) {
        s->kind = STRUCT_MERMAID, s->x = x, s->y = y;
    }
}

// Descobre as 3x3 regiões em volta de (x, y).
static void struct_resolve_near(int x, int y) {
    int rx0 = world_region_of(x), ry0 = world_region_of(y);
    for (int ry = ry0 - 1; ry <= ry0 + 1; ry++)
        for (int rx = rx0 - 1; rx <= rx0 + 1; rx++) struct_resolve(rx, ry);
}

// Forte do armeiro: um só, numa ilha perto do porto, longe das vilas e da
// sereia. Vem da semente do mapa. Se não achar lugar, fica sem forte (r = 0).
static void place_armory(void) {
    safe_zone_t *z = &g.safe_zones[ZONE_ARMORY];
    *z = (safe_zone_t){0, 0, 0};
    for (int i = 0; i < 20000; i++) {
        uint32_t h = world_hash(i, 0xA4E10, g.seed);
        int x = PORT_X + (int)(h % (2 * ARMORY_MAX_DIST + 1)) - ARMORY_MAX_DIST;
        int y = PORT_Y + (int)((h >> 16) % (2 * ARMORY_MAX_DIST + 1)) - ARMORY_MAX_DIST;
        if (!far_from(x, y, PORT_X, PORT_Y, ARMORY_MIN_DIST) || far_from(x, y, PORT_X, PORT_Y, ARMORY_MAX_DIST + 1)) continue;
        if (struct_near(x, y, STRUCT_VILLAGE, ARMORY_SPACING) || struct_near(x, y, STRUCT_MERMAID, ARMORY_SPACING)) continue;
        if (!is_coast(x, y)) continue;
        *z = (safe_zone_t){x, y, ARMORY_SAFE_R};
        return;
    }
}

// --- pescadores NPC ----------------------------------------------------------
//
// Cada NPC é um barco de verdade (player_t com ai = 1): pesca, vende, bate na
// costa, toma mordida e morre igual a qualquer um. A diferença é que, em vez
// de teclas, quem preenche dx e dy é o npc_think(), uma vez por tick.
//
// Uma viagem = sair do cais, pescar e vender. Duas camadas:
//   - o cérebro (brain.c) escolhe a ESTRATÉGIA no começo da viagem e, no fim,
//     recebe quanto ela rendeu por minuto;
//   - as regras abaixo EXECUTAM a estratégia: para onde ir, quando voltar e
//     onde vender. Essas não aprendem nada.

#define NPC_FULL_PCT 90                  // volta com o porão 90% cheio,
#define NPC_FISH_TIME (5 * 60 * TICK_HZ) // ou depois de 5 min pescando,
#define NPC_HURT_PCT 40                  // ou com menos de 40% da vida, ou se um bicho o caça
#define NPC_AREA_R 12        // pesca andando a até 12 células do centro da área
#define NPC_NEAR_MIN 20      // "perto de casa": área entre 20 e 50 células do cais de casa
#define NPC_NEAR_MAX 50
#define NPC_FAR_MIN 60       // "estoque cheio" e "vila": entre 60 e 150
#define NPC_FAR_MAX 150
#define NPC_SCHOOL_RANGE 150 // procura cardume a até 150 células
#define NPC_SHOP_RANGE 300   // e balcão para vender a até 300
#define NPC_OFF_PATH 3       // saiu mais que isso do caminho: recalcula
#define NPC_STUCK 20         // 2 s sem sair do lugar: recalcula
#define NPC_MAX_REPLANS 6    // depois disso, tenta um rumo qualquer por uns instantes
#define NPC_GOING_TIME (3 * 60 * TICK_HZ)  // 3 min sem chegar na área: pesca onde está
#define NPC_TRIP_TIME (20 * 60 * TICK_HZ)  // 20 min de viagem: chama o reboque
#define NPC_TOW_CENTS 5000                 // o reboque até em casa custa $50
#define NPC_VILLAGE_LIVE 300  // vila a até 300 células de alguém: os NPCs dela vão para o mar
#define NPC_VILLAGE_LEAVE 500 // ninguém a até 500 da vila nem do barco: o NPC vai embora
#define NPC_PIRATE_SLOTS 4    // os NPCs de vila não ocupam os últimos 4 slots: ficam para os piratas (PIRATE_MAX)

static const char *NPC_NAMES[NPC_MAX] = {
    "Seu Ze", "Dona Cida", "Tonho", "Biu", "Neca", "Dito", "Juca", "Lia",
    "Mane", "Tiao", "Rosa", "Quinzinho", "Nhanha", "Bento", "Firmino", "Didi",
    "Ditinho", "Zefa", "Nego", "Cotinha", "Lalau", "Mariazinha", "Chico", "Joca",
    "Toninho", "Bastiao", "Cleide", "Vadinho", "Naninha", "Zezinho", "Lurdes", "Pedrao",
    "Dorinha", "Zeca", "Ritinha", "Valdo", "Fia", "Tuca", "Nino", "Dona Lu",
    "Seu Bia", "Cacau", "Jaco", "Nena", "Duda", "Lico", "Tata", "Beto",
    "Cissa", "Jonas", "Maneco", "Dete", "Zuza", "Lalo", "Preta", "Nilo",
    "Tunico", "Geraldo", "Nonato", "Cema", "Quita", "Totonho", "Zilda", "Bira",
};

static npc_t *npc_of(int slot) { return &g.npcs[slot - HUMAN_SLOTS]; }
static int sign(int v) { return (v > 0) - (v < 0); }

// Uma célula de água entre `min` e `max` células de (cx, cy). 0 se não achou.
static int water_in_ring(int cx, int cy, int min, int max, int *x, int *y) {
    for (int tries = 0; tries < 60; tries++) {
        int dx = (int)rnd_below(2 * max + 1) - max, dy = (int)rnd_below(2 * max + 1) - max;
        if (cheb(dx, dy) < min || !tile_is_water(tile(cx + dx, cy + dy))) continue;
        *x = cx + dx, *y = cy + dy;
        return 1;
    }
    return 0;
}

// O cardume vivo mais perto do barco, a até NPC_SCHOOL_RANGE (-1 = nenhum).
static int npc_nearest_school(const player_t *p) {
    int best = -1, best_d = NPC_SCHOOL_RANGE + 1;
    for (int i = 0; i < MAX_SCHOOLS; i++) {
        const school_t *s = &g.schools[i];
        if (!s->alive) continue;
        int d = cheb(s->x - p->x, s->y - p->y);
        if (d < best_d) best_d = d, best = i;
    }
    return best;
}

// Quanto o porão vale no balcão `id` agora (com o bônus da espécie favorita da vila).
static uint64_t hold_value(const player_t *p, int id) {
    const market_t *m = market_get(id);
    uint8_t fav = id > 0 ? g.villages[id - 1].fav : FISH_NONE;
    uint64_t total = 0;
    for (int sp = 0; sp < FISH_COUNT; sp++) {
        uint32_t price = price_cents(m, sp);
        if (sp == fav) price = price * (100 + VILLAGE_BONUS_PCT) / 100;
        total += (uint64_t)price * prof(p)->hold[sp];
    }
    return total;
}

// Onde vender. "Vila": o balcão (até NPC_SHOP_RANGE) que paga mais pelo porão,
// mesmo longe. As outras: o balcão mais perto.
static int npc_pick_shop(const player_t *p, const npc_t *n) {
    if (n->brain.current != NPC_VILLAGE) return market_near(p);
    int best = 0;
    uint64_t best_v = hold_value(p, 0);
    for (int id = 1; id < market_count(); id++) {
        int x, y;
        market_pos(id, &x, &y);
        if (cheb(x - p->x, y - p->y) > NPC_SHOP_RANGE) continue;
        uint64_t v = hold_value(p, id);
        if (v > best_v) best_v = v, best = id;
    }
    return best;
}

// Calcula o caminho até (tx, ty). Muito longe para uma busca só, vai por
// pernas: um ponto de água a NPC_LEG células na direção do destino, e de lá
// calcula de novo. Sem caminho (0), o npc_follow vai em linha reta.
#define NPC_LEG 250
static int npc_plan(player_t *p, npc_t *n, int tx, int ty) {
    n->still = 0;
    int d = cheb(tx - p->x, ty - p->y);
    if (d > NPC_LEG) {
        int lx = p->x + (int)((int64_t)(tx - p->x) * NPC_LEG / d), ly = p->y + (int)((int64_t)(ty - p->y) * NPC_LEG / d);
        if (tile_is_water(tile(lx, ly)) || water_in_ring(lx, ly, 0, 16, &lx, &ly)) tx = lx, ty = ly;
    }
    if (path_find(&n->path, p->x, p->y, tx, ty)) return 1;
    n->path.len = 0;
    return 0;
}

static int npc_go(player_t *p, npc_t *n, uint8_t phase, int tx, int ty) {
    n->phase = phase;
    n->replans = 0;
    return npc_plan(p, n, tx, ty);
}

// O balcão de casa (0 = porto, 1 + v = vila v). -1 se a vila de casa saiu da
// lista de vilas descobertas (a lista recomeça quando enche) e ainda não voltou.
static int npc_home_shop(const npc_t *n) {
    for (int id = 0; id < market_count(); id++) {
        int x, y;
        market_pos(id, &x, &y);
        if (x == n->home_x && y == n->home_y) return id;
    }
    return -1;
}

// Volta para vender. Se não tem caminho até o balcão escolhido, tenta o de
// casa e, por último, o porto.
static void npc_go_sell(player_t *p, npc_t *n) {
    n->shop = npc_pick_shop(p, n);
    int x, y;
    market_pos(n->shop, &x, &y);
    if (npc_go(p, n, NPC_RETURNING, x, y)) return;
    int home = npc_home_shop(n);
    if (home > 0 && home != n->shop) {
        n->shop = home;
        if (npc_go(p, n, NPC_RETURNING, n->home_x, n->home_y)) return;
    }
    if (n->shop == 0) return;
    n->shop = 0;
    npc_go(p, n, NPC_RETURNING, DOCK_X, DOCK_Y);
}

// Aceitou uma entrega do quadro: volta já, para o balcão do favor.
static void npc_deliver(int slot, int shop, int x, int y) {
    npc_t *n = npc_of(slot);
    n->shop = shop;
    npc_go(&g.players[slot], n, NPC_RETURNING, x, y);
}

// (x, y) já está em (tx, ty) ou chega lá num passo, sem cortar quina de ilha?
// "Colado" sozinho não basta: do lado de uma pedra, a célula de depois dela
// está colada, mas o caminho dá a volta.
static int one_step(int x, int y, int tx, int ty) {
    int dx = tx - x, dy = ty - y;
    if (cheb(dx, dy) > 1) return 0;
    if (dx && dy) return tile_is_sailable(tile(tx, y)) && tile_is_sailable(tile(x, ty));
    return 1;
}

// Anda pelo caminho até (tx, ty). Devolve 1 quando chegou (a 1 célula).
static int npc_follow(player_t *p, npc_t *n, int tx, int ty) {
    if (cheb(p->x - tx, p->y - ty) <= 1) return 1;
    path_t *pa = &n->path;
    int ax = tx, ay = ty; // para onde apontar
    int lost = n->still > NPC_STUCK;
    if (pa->len) {
        // Avança até a célula mais adiante (das 8 próximas) que o barco já
        // alcançou: está nela ou a um passo livre dela. O leme não deixa
        // acertar a célula em cheio, e exigir isso faz o barco rodar em volta.
        // Andou no caminho: as tentativas de recalcular zeram.
        for (int i = pa->next; i < pa->len && i < pa->next + 8; i++)
            if (one_step(p->x, p->y, pa->x[i], pa->y[i])) pa->next = i + 1, n->replans = 0;
        if (pa->next >= pa->len) { // fim de uma perna (destino longe): calcula a próxima
            npc_plan(p, n, tx, ty);
            return 0;
        }
        // Mira a próxima célula do caminho: é vizinha e a busca já garantiu
        // que dá para ir até ela sem cortar quina.
        ax = pa->x[pa->next], ay = pa->y[pa->next];
        if (cheb(ax - p->x, ay - p->y) > NPC_OFF_PATH) lost = 1;
    }
    if (lost && n->replans < NPC_MAX_REPLANS) {
        n->replans++;
        npc_plan(p, n, tx, ty);
    } else if (lost) {
        // Recalculou demais sem sair do lugar: um rumo qualquer por uns
        // instantes e depois tenta de novo do zero.
        n->still = 0, n->replans = 0;
        p->dx = (int8_t)((int)rnd_below(3) - 1), p->dy = (int8_t)((int)rnd_below(3) - 1);
        return 0;
    }
    p->dx = (int8_t)sign(ax - p->x);
    p->dy = (int8_t)sign(ay - p->y);
    return 0;
}

// Pesca andando em volta do centro da área (a pesca passiva só acontece com o
// barco andando). Muda de rumo de tempos em tempos ou quando bate.
static void npc_wander(player_t *p, npc_t *n) {
    if (g.tick < n->next_turn && n->still < 5) return;
    n->next_turn = g.tick + 2 * TICK_HZ + rnd_below(4 * TICK_HZ);
    n->still = 0;
    if (cheb(p->x - n->area_x, p->y - n->area_y) > NPC_AREA_R) {
        p->dx = (int8_t)sign(n->area_x - p->x), p->dy = (int8_t)sign(n->area_y - p->y);
        return;
    }
    for (int tries = 0; tries < 8; tries++) {
        int d = (int)rnd_below(8);
        if (!tile_is_water(tile(p->x + 3 * DIR_X[d], p->y + 3 * DIR_Y[d]))) continue;
        p->dx = DIR_X[d], p->dy = DIR_Y[d];
        return;
    }
}

// Começo de viagem: o cérebro escolhe a estratégia e as regras escolhem o destino.
static void npc_start_trip(int slot) {
    player_t *p = &g.players[slot];
    npc_t *n = npc_of(slot);
    int strategy = brain_choose(&n->brain);
    n->trip_start = g.tick;
    n->money_start = prof(p)->money;
    n->school = -1;
    // Conta para todo mundo a estratégia nova (o cliente mostra perto do barco).
    writer_t w = writer(out, sizeof out);
    write_player_info(&w, slot);
    send_all(&w);
    // Centro de onde sorteia as áreas: o porto (ele é uma baía, o cais fica na
    // beira) ou o cais da vila.
    int cx0 = n->villager ? n->home_x : PORT_X, cy0 = n->villager ? n->home_y : PORT_Y;
    int x = p->x, y = p->y, ok = 0;
    if (strategy == NPC_SCHOOL) {
        n->school = npc_nearest_school(p);
        if (n->school >= 0) x = g.schools[n->school].x, y = g.schools[n->school].y, ok = 1;
    } else if (strategy == NPC_FULL_STOCK || strategy == NPC_VILLAGE) {
        // Das 12 áreas sorteadas longe de casa, a de mais peixe.
        int best = -1;
        for (int i = 0; i < 12; i++) {
            int cx, cy;
            if (!water_in_ring(cx0, cy0, NPC_FAR_MIN, NPC_FAR_MAX, &cx, &cy)) continue;
            int st = stock_get(cx, cy);
            if (st > best) best = st, x = cx, y = cy, ok = 1;
        }
    }
    // "Perto de casa", ou não achou nada melhor. Área sem caminho: sorteia outra.
    if (!ok) water_in_ring(cx0, cy0, NPC_NEAR_MIN, NPC_NEAR_MAX, &x, &y);
    for (int tries = 0; !npc_go(p, n, NPC_GOING, x, y) && tries < 3; tries++)
        water_in_ring(cx0, cy0, NPC_NEAR_MIN, NPC_NEAR_MAX, &x, &y);
    n->area_x = x, n->area_y = y;
}

// Fim de viagem (vendeu, ou morreu): o cérebro recebe quanto rendeu por minuto.
static void npc_end_trip(int slot) {
    player_t *p = &g.players[slot];
    npc_t *n = npc_of(slot);
    uint32_t ticks = g.tick - n->trip_start;
    if (ticks < TICK_HZ) ticks = TICK_HZ;
    int64_t gain = (int64_t)prof(p)->money - n->money_start; // já com o conserto descontado
    brain_reward(&n->brain, (int32_t)(gain * 60 * TICK_HZ / ticks)); // centavos por minuto
    npc_start_trip(slot);
}

// Põe o barco na água em volta do cais de casa (o porto usa o find_spawn de sempre).
static void npc_place_home(player_t *p, const npc_t *n) {
    if (!n->villager) {
        find_spawn(p);
        return;
    }
    int x = n->home_x, y = n->home_y;
    water_in_ring(n->home_x, n->home_y, 2, 6, &x, &y);
    p->x = x, p->y = y;
}

static void pirate_died(int slot, int killer);

// Afundou: o jogo já pôs o barco no porto; quem mora numa vila volta para ela.
// O pirata não volta: sai do mar (ver pirate_died).
static void npc_died(int slot, int killer) {
    if (is_pirate(slot)) {
        pirate_died(slot, killer);
        return;
    }
    g.npc_deaths++;
    if (npc_of(slot)->villager) npc_place_home(&g.players[slot], npc_of(slot));
    npc_end_trip(slot);
}

// Hora de voltar? Porão cheio, pescou demais, barco machucado (e com dinheiro
// para o conserto) ou um bicho caçando.
static int npc_should_return(int slot, const npc_t *n) {
    const player_t *p = &g.players[slot];
    if (hold_count(p) * 100 >= p->capacity * NPC_FULL_PCT) return 1;
    if (n->phase == NPC_FISHING && g.tick - n->fish_start > NPC_FISH_TIME) return 1;
    // Machucado só volta se der para pagar o conserto. Sem dinheiro, voltar não
    // adianta (vende nada, não conserta e sai de novo): pesca devagar até encher.
    int missing = hp_max(p) - hp(p);
    if (hp(p) * 100 < hp_max(p) * NPC_HURT_PCT && prof(p)->money >= (uint32_t)missing * REPAIR_CENTS_PER_HP) return 1;
    for (int i = 0; i < MAX_PREDATORS; i++) { // caçado (boto seguindo não é caça)
        const predator_t *pd = &g.predators[i];
        if (pd->alive && pd->target == slot && pd->kind != PRED_BOTO && pd->kind != PRED_JELLY && pd->mode != PMODE_FLEE) return 1;
    }
    for (int i = HUMAN_SLOTS; i < MAX_PLAYERS; i++) // caçado por um pirata
        if (is_pirate(i) && npc_of(i)->prey == slot) return 1;
    return g.boss.kind && g.boss.target == slot;
}

// Seguindo um cardume: dentro dele, para (a pesca do cardume não precisa
// andar); fora, vai até ele. Devolve 0 se o cardume sumiu.
static int npc_school(player_t *p, npc_t *n) {
    if (n->school < 0 || !g.schools[n->school].alive) return 0;
    const school_t *s = &g.schools[n->school];
    int dx = s->x - p->x, dy = s->y - p->y;
    if (dist2(dx, dy) < (int64_t)s->r * s->r) p->dx = p->dy = 0;
    else p->dx = (int8_t)sign(dx), p->dy = (int8_t)sign(dy);
    return 1;
}

// Reboque: o NPC encalhou num canto que as regras não resolvem (acontece, o
// leme tem inércia e algumas costas são enroscadas). Vai para o cais de casa
// com o porão como está e paga o reboque, que entra na recompensa como
// prejuízo: a estratégia que o levou para lá fica com a média mais baixa.
static void npc_tow(int slot) {
    player_t *p = &g.players[slot];
    npc_t *n = npc_of(slot);
    profile_t *pr = prof(p);
    pr->money = pr->money > NPC_TOW_CENTS ? pr->money - NPC_TOW_CENTS : 0;
    p->vel = 0, p->speed_q = 0;
    p->x = n->home_x, p->y = n->home_y; // deixa no cais: no próximo tick ele vende e a viagem acaba
    g.npc_tows++;
    n->path.len = 0;
    int home = npc_home_shop(n);
    if (home < 0) { // a vila de casa não está na lista agora: fica com o porão e sai de novo
        npc_end_trip(slot);
        return;
    }
    n->phase = NPC_RETURNING, n->shop = home;
}

// Água-viva a até 2 células: o NPC vira para o lado contrário. Depois o
// caminho se ajeita sozinho (npc_follow recalcula quando precisa).
static void npc_dodge_jelly(player_t *p) {
    int sx = 0, sy = 0, any = 0;
    for (int i = 0; i < MAX_PREDATORS; i++) {
        const predator_t *pd = &g.predators[i];
        if (!pd->alive || pd->kind != PRED_JELLY || cheb(pd->x - p->x, pd->y - p->y) > 2) continue;
        sx += (p->x > pd->x) - (p->x < pd->x), sy += (p->y > pd->y) - (p->y < pd->y), any = 1;
    }
    if (!any) return;
    int dx = (sx > 0) - (sx < 0), dy = (sy > 0) - (sy < 0);
    if (!dx && !dy) dx = -p->dx, dy = -p->dy; // bem no meio delas: volta por onde veio
    if (tile_is_sailable(tile(p->x + dx, p->y + dy))) p->dx = (int8_t)dx, p->dy = (int8_t)dy;
}

static void npc_think_trip(int slot);
static void pirate_think(int slot);

static void npc_think(int slot) {
    if (is_pirate(slot)) {
        pirate_think(slot);
        return;
    }
    npc_think_trip(slot);
    if (g.players[slot].state == SLOT_PLAYING) npc_dodge_jelly(&g.players[slot]);
}

static void npc_think_trip(int slot) {
    player_t *p = &g.players[slot];
    npc_t *n = npc_of(slot);
    if (g.tick - n->trip_start > NPC_TRIP_TIME && g.tick % TICK_HZ == 0 && n->phase == NPC_RETURNING) {
        npc_tow(slot);
        return;
    }
    if (p->x == n->last_x && p->y == n->last_y) {
        if (n->still < 255) n->still++;
    } else {
        n->still = 0, n->last_x = p->x, n->last_y = p->y;
    }
    // Chegou num balcão voltando para vender: vende tudo, conserta e começa outra viagem.
    if (n->phase == NPC_RETURNING && at_shop(p)) {
        favor_try_deliver(slot); // se aceitou uma entrega deste balcão, entrega antes de vender o resto
        sell(slot, FISH_NONE);
        repair(slot);
        g.npc_trips++;
        npc_end_trip(slot);
        return;
    }
    if (n->phase != NPC_RETURNING && npc_should_return(slot, n)) {
        npc_go_sell(p, n);
        return;
    }
    switch (n->phase) {
    case NPC_GOING: {
        int arrived;
        if (n->brain.current == NPC_SCHOOL && n->school >= 0) {
            if (!g.schools[n->school].alive) n->school = npc_nearest_school(p);
            if (n->school < 0) { // sem cardume: pesca onde está
                n->area_x = p->x, n->area_y = p->y;
                arrived = 1;
            } else {
                const school_t *s = &g.schools[n->school];
                arrived = cheb(s->x - p->x, s->y - p->y) <= s->r + 2 || npc_follow(p, n, s->x, s->y);
            }
        } else {
            arrived = npc_follow(p, n, n->area_x, n->area_y);
        }
        if (!arrived && g.tick - n->trip_start > NPC_GOING_TIME) { // não chega nunca: pesca aqui
            n->area_x = p->x, n->area_y = p->y, n->school = -1;
            arrived = 1;
        }
        if (arrived) n->phase = NPC_FISHING, n->fish_start = g.tick;
        break;
    }
    case NPC_FISHING:
        if (n->brain.current == NPC_SCHOOL && !npc_school(p, n)) {
            // O cardume foi embora: o próximo, se estiver perto; senão pesca andando ali.
            int next = npc_nearest_school(p);
            if (next >= 0 && cheb(g.schools[next].x - p->x, g.schools[next].y - p->y) <= 60) {
                n->school = next;
                npc_go(p, n, NPC_GOING, g.schools[next].x, g.schools[next].y);
            } else {
                n->school = -1;
                n->area_x = p->x, n->area_y = p->y;
            }
        }
        if (n->school < 0) npc_wander(p, n);
        break;
    case NPC_RETURNING: {
        if (n->shop >= market_count()) { // a lista de vilas recomeçou: escolhe de novo
            npc_go_sell(p, n);
            break;
        }
        int x, y;
        market_pos(n->shop, &x, &y);
        npc_follow(p, n, x, y);
        break;
    }
    }
}

// Põe um NPC novo no mar, morando no cais (home_x, home_y). Devolve o slot,
// ou -1 se não tem slot livre. Começa do zero: perfil novo e cérebro sem
// nenhuma média (cada slot com um sorteio diferente).
static int npc_spawn(int home_x, int home_y, int villager) {
    for (int slot = HUMAN_SLOTS; slot < MAX_PLAYERS; slot++) {
        player_t *p = &g.players[slot];
        if (p->state != SLOT_FREE) continue;
        int i = slot - HUMAN_SLOTS;
        profile_t *pr = &g.npc_profiles[i];
        *pr = (profile_t){.used = 1};
        memcpy(pr->name, NPC_NAMES[i], strlen(NPC_NAMES[i]) + 1); // todos cabem em NAME_MAX_LEN
        item_t rod; // a mesma vara comum de quem começa
        do rod = item_new(ITEM_VARA, rnd());
        while (item_info(rod).rarity != RARITY_COMMON);
        pr->bag[0] = rod;
        pr->equipped[EQUIP_TOOL] = 1;
        *p = (player_t){.state = SLOT_PLAYING, .ai = 1, .profile = i, .color = (uint8_t)rnd_below(6)};
        update_stats(p);
        npc_t *n = npc_of(slot);
        *n = (npc_t){.school = -1, .home_x = home_x, .home_y = home_y, .villager = (uint8_t)villager};
        npc_place_home(p, n);
        brain_init(&n->brain, NPC_STRATEGIES, g.seed ^ (uint32_t)(slot * 0x9E3779B9u) ^ g.tick);
        npc_start_trip(slot); // já apresenta o NPC para quem está jogando
        return slot;
    }
    return -1;
}

// O NPC sai do jogo (o porão e o dinheiro vão junto). O slot fica livre para
// outro NPC, que chega com um S_PLAYER novo.
static void npc_remove(int slot) {
    g.boss.dmg[slot] = 0;
    g.ghost_dmg[slot] = 0;
    g.players[slot].state = SLOT_FREE;
    g.npc_left++;
}

// Quantos slots de NPC estão livres agora.
static int free_npc_slots(void) {
    int n = 0;
    for (int slot = HUMAN_SLOTS; slot < MAX_PLAYERS; slot++) n += g.players[slot].state == SLOT_FREE;
    return n;
}

// Tem alguém (gente) a até `r` células de (x, y)?
static int human_within(int x, int y, int r) {
    for (int i = 0; i < HUMAN_SLOTS; i++) {
        const player_t *h = &g.players[i];
        if (is_human(h) && cheb(h->x - x, h->y - y) <= r) return 1;
    }
    return 0;
}

// Uma vez por segundo: NPCs de vila vão embora quando não tem ninguém por
// perto, e cada vila perto de alguém ganha um morador por segundo até ter
// g.npc_per_village. Assim os slots ficam onde tem gente para ver.
static void npc_villages(void) {
    if (g.npc_per_village <= 0) return;
    int count[MAX_VILLAGES] = {0};
    for (int slot = HUMAN_SLOTS; slot < MAX_PLAYERS; slot++) {
        const player_t *p = &g.players[slot];
        const npc_t *n = npc_of(slot);
        if (p->state != SLOT_PLAYING || !n->villager) continue;
        if (!human_within(n->home_x, n->home_y, NPC_VILLAGE_LEAVE) && !human_within(p->x, p->y, NPC_VILLAGE_LEAVE)) {
            npc_remove(slot);
            continue;
        }
        int v = npc_home_shop(n) - 1;
        if (v >= 0) count[v]++;
    }
    for (int v = 0; v < g.village_count; v++) {
        const village_t *vi = &g.villages[v];
        if (count[v] >= g.npc_per_village || !human_within(vi->x, vi->y, NPC_VILLAGE_LIVE)) continue;
        if (free_npc_slots() <= NPC_PIRATE_SLOTS) return; // os últimos slots ficam para os piratas
        if (npc_spawn(vi->x, vi->y, 1) < 0) return; // sem slot livre
    }
}

int game_add_npcs(int count) {
    int added = 0;
    while (added < count && npc_spawn(DOCK_X, DOCK_Y, 0) >= 0) added++;
    return added;
}

void game_village_npcs(int n) { g.npc_per_village = clamp_int(n, 0, NPC_MAX); }

void game_adaptive_market(int on) { g.fixed_demand = !on; }

// --- piratas -------------------------------------------------------------------
//
// O pirata é um barco de verdade, igual ao pescador NPC (player_t com ai = 1,
// num slot de NPC): anda com o mesmo leme, toma tiro, mordida e bate na costa.
// Não pesca nem vende. Tem um canhão e caça barcos (gente ou pescador NPC).
//
// Uma caçada = escolher a presa, ir atrás, atirar e, se afundar a presa,
// pegar a bag dela. Duas camadas, como no NPC:
//   - o cérebro (brain.c) escolhe COMO escolher a presa: a mais rica, a mais
//     fraca ou a mais sozinha. No fim da caçada recebe o lucro: o que entrou
//     no porão menos o conserto da avaria que levou (e menos um tanto, se o
//     pirata afundou). Um cérebro só para todos os piratas, que fica entre
//     um pirata e outro: a irmandade aprende junto.
//   - as regras abaixo EXECUTAM a caçada. Essas não aprendem.
// Ferido, o pirata foge e some no horizonte. Afundado, larga a bag (o porão,
// com o saque) e o porto paga a recompensa para quem afundou.

#define PIRATE_MAX NPC_PIRATE_SLOTS       // piratas no mar ao mesmo tempo (4)
#define PIRATE_FIRST (5 * 60 * TICK_HZ)   // o primeiro só depois de 5 min de servidor
#define PIRATE_RESPAWN (2 * 60 * TICK_HZ) // depois, no máximo um novo a cada 2 min
#define PIRATE_MIN_PORT 120               // só aparece para quem está a 120 células ou mais do porto
#define PIRATE_NEAR 200                   // e que não tem outro pirata a até 200 células
#define PIRATE_SPAWN_MIN 60               // nasce entre 60 e 100 células desse barco (fora da tela)
#define PIRATE_SPAWN_MAX 100
#define PIRATE_SENSE 40                   // de quantas células vê uma presa
#define PIRATE_KEEP 8                     // chega até 8 células e fica rodeando, atirando (o canhão alcança 18)
#define PIRATE_HUNT_TIME (2 * 60 * TICK_HZ) // 2 min sem afundar: desiste
#define PIRATE_LOOT_TIME (30 * TICK_HZ)     // 30 s para pegar a bag
#define PIRATE_FLEE_PCT 30                // com menos de 30% da vida, foge
#define PIRATE_LEAVE 120                  // fugindo, some quando não tem gente a até 120 células
#define PIRATE_GONE 500                   // ninguém a até 500: vai embora
#define PIRATE_BOUNTY_CENTS 8000          // $80 para quem afundar um
#define PIRATE_DEATH_COST 20000           // afundar "custa" $200 na recompensa da caçada
#define PIRATE_CARGO_MIN 5                // peixes de saque no porão quando nasce
#define PIRATE_CARGO_MAX 20

// Fases da caçada (no npc_t.phase do pirata).
enum { PIRATE_PROWL = 0, PIRATE_HUNT, PIRATE_LOOT, PIRATE_FLEE };

static const char *PIRATE_NAMES[] = {
    "Barba Ruiva", "Ze Caolho", "Dona Bala", "Cap. Ferrugem",
    "Maria Polvora", "Tonho Gancho", "Perna de Pau", "Sete Facas",
};
#define PIRATE_NAME_COUNT (int)(sizeof PIRATE_NAMES / sizeof PIRATE_NAMES[0])

static int is_pirate(int slot) {
    return slot >= HUMAN_SLOTS && slot < MAX_PLAYERS && g.players[slot].state == SLOT_PLAYING && g.players[slot].ai &&
           npc_of(slot)->pirate;
}

// Quanto o porão vale no porto, para o lucro da caçada.
static uint64_t pirate_loot(const player_t *p) { return hold_value(p, 0); }

// A nota da presa `t` para o jeito `arm` (maior = melhor presa).
static int64_t pirate_score(int arm, int t) {
    const player_t *q = &g.players[t];
    if (arm == PIRATE_RICH) return (int64_t)prof(q)->money + (int64_t)pirate_loot(q);
    if (arm == PIRATE_WEAK) return -hp(q);
    // Sozinho: a distância até o outro barco mais perto dele (sem contar piratas).
    int near = 999;
    for (int o = 0; o < MAX_PLAYERS; o++) {
        const player_t *r = &g.players[o];
        if (o == t || r->state != SLOT_PLAYING || is_pirate(o)) continue;
        int d = cheb(r->x - q->x, r->y - q->y);
        if (d < near) near = d;
    }
    return near;
}

// A presa do jeito `arm` entre os barcos a até PIRATE_SENSE (-1 = nenhuma).
static int pirate_pick(const player_t *p, int arm) {
    int best = -1;
    int64_t best_score = 0;
    for (int t = 0; t < MAX_PLAYERS; t++) {
        const player_t *q = &g.players[t];
        if (q == p || is_pirate(t) || !attackable(q) || cheb(q->x - p->x, q->y - p->y) > PIRATE_SENSE) continue;
        int64_t s = pirate_score(arm, t);
        if (best < 0 || s > best_score) best = t, best_score = s;
    }
    return best;
}

// Tem presa à vista? (qualquer jeito serve para saber se tem)
static int pirate_sees_prey(const player_t *p) { return pirate_pick(p, PIRATE_WEAK) >= 0; }

static void pirate_start_hunt(int slot) {
    player_t *p = &g.players[slot];
    npc_t *n = npc_of(slot);
    n->arm = (uint8_t)brain_choose(&g.pirate_brain);
    n->prey = (int8_t)pirate_pick(p, n->arm);
    n->phase = PIRATE_HUNT;
    n->hunt_start = g.tick;
    n->loot_start = pirate_loot(p);
    n->dmg_start = prof(p)->damage;
    n->path.len = 0;
    // Conta para todo mundo como ele escolheu (o cliente mostra perto do barco).
    writer_t w = writer(out, sizeof out);
    write_player_info(&w, slot);
    send_all(&w);
}

// Fim da caçada: o cérebro recebe o lucro (mais `extra`, que é negativo
// quando o pirata afundou) e o pirata volta a rondar ali.
static void pirate_end_hunt(int slot, int64_t extra) {
    player_t *p = &g.players[slot];
    npc_t *n = npc_of(slot);
    if (n->phase != PIRATE_HUNT && n->phase != PIRATE_LOOT) return;
    int64_t gain = (int64_t)pirate_loot(p) - (int64_t)n->loot_start;
    int64_t dmg = (int64_t)prof(p)->damage - n->dmg_start;
    int64_t reward = gain - (dmg > 0 ? dmg : 0) * REPAIR_CENTS_PER_HP + extra;
    if (reward > INT32_MAX) reward = INT32_MAX;
    if (reward < -INT32_MAX) reward = -INT32_MAX;
    // O cérebro é um só: diz para ele qual braço esta caçada usou antes de dar a recompensa
    // (outro pirata pode ter escolhido outro braço no meio tempo).
    g.pirate_brain.current = n->arm;
    brain_reward(&g.pirate_brain, (int32_t)reward);
    g.pirate_hunts++;
    n->phase = PIRATE_PROWL, n->prey = -1, n->path.len = 0;
    n->area_x = p->x, n->area_y = p->y;
}

// O pirata afundou a presa em (x, y): vai pegar a bag.
static void pirate_sank(int pirate, int x, int y) {
    npc_t *n = npc_of(pirate);
    g.pirate_kills++;
    if (n->phase != PIRATE_HUNT) return; // afundou alguém de passagem: segue o que estava fazendo
    n->phase = PIRATE_LOOT, n->prey = -1, n->path.len = 0;
    n->bag_x = x, n->bag_y = y, n->fish_start = g.tick;
}

// Passou por cima de uma bag de peixe (de quem for): leva o que couber no porão.
static void pirate_pick_up(int slot) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    int changed = 0;
    for (int i = 0; i < MAX_DROPS; i++) {
        drop_t *d = &g.drops[i];
        if (!d->alive || d->loot.kind != LOOT_BAG || iabs(d->x - p->x) > 1 || iabs(d->y - p->y) > 1) continue;
        int left = 0;
        for (int f = 0; f < FISH_COUNT; f++) {
            int room = p->capacity - hold_count(p);
            int take = d->loot.fish[f] < room ? d->loot.fish[f] : room;
            pr->hold[f] = (uint16_t)(pr->hold[f] + take);
            d->loot.fish[f] = (uint16_t)(d->loot.fish[f] - take);
            left += d->loot.fish[f];
        }
        if (!left) d->alive = 0, changed = 1; // o que não coube fica boiando
    }
    if (changed) send_marks(-1);
}

// Ainda tem bag de peixe a até 2 células de (x, y)?
static int bag_near(int x, int y) {
    for (int i = 0; i < MAX_DROPS; i++) {
        const drop_t *d = &g.drops[i];
        if (d->alive && d->loot.kind == LOOT_BAG && iabs(d->x - x) <= 2 && iabs(d->y - y) <= 2) return 1;
    }
    return 0;
}

// Vai até (tx, ty) pelo caminho. Se o alvo andou muito desde que o caminho foi
// calculado, joga o caminho fora (npc_follow vai reto e recalcula se travar).
static void pirate_go(player_t *p, npc_t *n, int tx, int ty) {
    path_t *pa = &n->path;
    if (pa->len && cheb(pa->x[pa->len - 1] - tx, pa->y[pa->len - 1] - ty) > 8) pa->len = 0;
    npc_follow(p, n, tx, ty);
}

static void pirate_think(int slot) {
    player_t *p = &g.players[slot];
    npc_t *n = npc_of(slot);
    if (p->x == n->last_x && p->y == n->last_y) {
        if (n->still < 255) n->still++;
    } else {
        n->still = 0, n->last_x = p->x, n->last_y = p->y;
    }
    // Ferido: larga a caçada e foge (do barco de gente mais perto).
    if (n->phase != PIRATE_FLEE && hp(p) * 100 < hp_max(p) * PIRATE_FLEE_PCT) {
        pirate_end_hunt(slot, 0);
        n->phase = PIRATE_FLEE;
    }
    switch (n->phase) {
    case PIRATE_FLEE: {
        int best = -1, best_d = 0;
        for (int t = 0; t < MAX_PLAYERS; t++) {
            const player_t *q = &g.players[t];
            int d = cheb(q->x - p->x, q->y - p->y);
            if (q->state == SLOT_PLAYING && !is_pirate(t) && (best < 0 || d < best_d)) best = t, best_d = d;
        }
        if (best < 0) { p->dx = p->dy = 0; break; }
        const player_t *q = &g.players[best];
        int dx = -sign(q->x - p->x), dy = -sign(q->y - p->y);
        if (!dx && !dy) dx = 1;
        // Bateu na costa: tenta de lado.
        if (n->still > 5) { int t = dx; dx = -dy, dy = t; }
        p->dx = (int8_t)dx, p->dy = (int8_t)dy;
        break;
    }
    case PIRATE_PROWL:
        if (g.tick % TICK_HZ == 0 && pirate_sees_prey(p)) {
            pirate_start_hunt(slot);
            break;
        }
        npc_wander(p, n);
        break;
    case PIRATE_HUNT: {
        const player_t *q = n->prey >= 0 ? &g.players[n->prey] : 0;
        if (!q || !attackable(q) || far_from(q->x, q->y, p->x, p->y, PIRATE_SENSE * 2) ||
            g.tick - n->hunt_start > PIRATE_HUNT_TIME) {
            pirate_end_hunt(slot, 0); // a presa escapou (zona segura, longe) ou cansou
            break;
        }
        int d = cheb(q->x - p->x, q->y - p->y);
        if (d > PIRATE_KEEP) {
            pirate_go(p, n, q->x, q->y);
        } else {
            // Perto: roda em volta da presa (de lado para ela), sem encostar.
            int dx = -sign(q->y - p->y), dy = sign(q->x - p->x);
            if (!tile_is_sailable(tile(p->x + 2 * dx, p->y + 2 * dy))) dx = -dx, dy = -dy;
            p->dx = (int8_t)dx, p->dy = (int8_t)dy;
        }
        const weapon_t *wp = weapon(p);
        if (wp && d < wp->range) fire(slot, q->x, q->y); // fire() espera a recarga
        break;
    }
    case PIRATE_LOOT:
        // Pegou tudo (ou alguém pegou antes): a bag sumiu. Ou demorou demais.
        if (!bag_near(n->bag_x, n->bag_y) || g.tick - n->fish_start > PIRATE_LOOT_TIME) {
            pirate_end_hunt(slot, 0);
            break;
        }
        pirate_go(p, n, n->bag_x, n->bag_y);
        break;
    }
}

// O pirata sai do mar. O slot fica livre para outro NPC ou pirata.
static void pirate_remove(int slot) {
    g.boss.dmg[slot] = 0;
    g.ghost_dmg[slot] = 0;
    g.players[slot].state = SLOT_FREE;
}

// Afundou (die() já largou a bag com o porão dele): a caçada conta como
// prejuízo, quem afundou leva a recompensa e o pirata sai do mar.
static void pirate_died(int slot, int killer) {
    pirate_end_hunt(slot, -PIRATE_DEATH_COST);
    g.pirates_sunk++;
    if (killer >= 0 && killer < MAX_PLAYERS && g.players[killer].state == SLOT_PLAYING && !is_pirate(killer)) {
        prof(&g.players[killer])->money += PIRATE_BOUNTY_CENTS;
        send_event(killer, EV_PIRATE_SUNK, (uint8_t)slot, 0, PIRATE_BOUNTY_CENTS);
        send_rank(-1);
    }
    pirate_remove(slot);
}

// Um pirata novo em (x, y), com canhão e o porão com um pouco de saque.
// Devolve o slot, ou -1 se não tem slot livre.
static int pirate_spawn(int x, int y) {
    for (int slot = HUMAN_SLOTS; slot < MAX_PLAYERS; slot++) {
        player_t *p = &g.players[slot];
        if (p->state != SLOT_FREE) continue;
        int i = slot - HUMAN_SLOTS;
        profile_t *pr = &g.npc_profiles[i];
        *pr = (profile_t){.used = 1};
        const char *name = PIRATE_NAMES[g.pirate_names++ % PIRATE_NAME_COUNT];
        memcpy(pr->name, name, strlen(name) + 1); // todos cabem em NAME_MAX_LEN
        item_t gun; // um canhão comum
        do gun = item_new(ITEM_CANHAO, rnd());
        while (item_info(gun).rarity != RARITY_COMMON);
        pr->bag[0] = gun;
        pr->equipped[EQUIP_WEAPON] = 1;
        // Barco um nível acima do de fábrica (passo 12): a vela 1 deixa ele um
        // pouco mais rápido que quem começa (6 contra 5), e o casco 1 dá 125 de
        // vida. Sem isso o pirata não alcançava ninguém e os tubarões afundavam
        // quase todos.
        pr->boat[PART_SAIL] = 1, pr->boat[PART_HULL] = 1, pr->boat[PART_RUDDER] = 1;
        *p = (player_t){.state = SLOT_PLAYING, .ai = 1, .profile = i, .x = x, .y = y};
        update_stats(p);
        int cargo = PIRATE_CARGO_MIN + (int)rnd_below(PIRATE_CARGO_MAX - PIRATE_CARGO_MIN + 1);
        for (int k = 0; k < cargo && hold_count(p) < p->capacity; k++) pr->hold[rnd_below(FISH_COUNT)]++;
        npc_t *n = npc_of(slot);
        *n = (npc_t){.pirate = 1, .prey = -1, .school = -1, .area_x = x, .area_y = y, .home_x = x, .home_y = y};
        writer_t w = writer(out, sizeof out);
        write_player_info(&w, slot);
        send_all(&w);
        return slot;
    }
    return -1;
}

// Uma vez por segundo: piratas longe de todo mundo (ou fugindo e já fora de
// vista) vão embora, e de tempos em tempos nasce um perto de quem está longe
// do porto e sem pirata por perto.
static void pirates_update(void) {
    int count = 0;
    for (int slot = HUMAN_SLOTS; slot < MAX_PLAYERS; slot++) {
        if (!is_pirate(slot)) continue;
        const player_t *p = &g.players[slot];
        int leave = npc_of(slot)->phase == PIRATE_FLEE ? PIRATE_LEAVE : PIRATE_GONE;
        if (!human_within(p->x, p->y, leave)) {
            pirate_end_hunt(slot, 0);
            pirate_remove(slot);
            continue;
        }
        count++;
    }
    if (g.tick < g.next_pirate || count >= PIRATE_MAX) return;
    for (int h = 0; h < HUMAN_SLOTS; h++) {
        const player_t *who = &g.players[h];
        if (!is_human(who) || !far_from(who->x, who->y, PORT_X, PORT_Y, PIRATE_MIN_PORT) || in_safe_zone(who->x, who->y)) continue;
        int near = 0;
        for (int slot = HUMAN_SLOTS; slot < MAX_PLAYERS && !near; slot++)
            near = is_pirate(slot) && cheb(g.players[slot].x - who->x, g.players[slot].y - who->y) <= PIRATE_NEAR;
        if (near) continue;
        for (int tries = 0; tries < 10; tries++) {
            int x, y;
            if (!water_in_ring(who->x, who->y, PIRATE_SPAWN_MIN, PIRATE_SPAWN_MAX, &x, &y)) continue;
            tile_t t = tile(x, y);
            if ((t != TILE_DEEP && t != TILE_WATER) || in_safe_zone(x, y)) continue;
            if (pirate_spawn(x, y) >= 0) g.next_pirate = g.tick + PIRATE_RESPAWN;
            return; // um por vez
        }
    }
}

// --- quadro de favores --------------------------------------------------------
//
// Um capitão pede um favor a outro e deixa a recompensa em garantia: o
// dinheiro sai na hora de pedir e o servidor guarda (no perfil, em `escrow`,
// para não sumir se o servidor reiniciar). Ela vai para quem cumprir, ou volta
// para quem pediu se o prazo acabar ou se ele cancelar antes de alguém aceitar.
//   - entrega: trazer `count` peixes de `species` até o balcão onde foi pedido;
//   - escolta: ficar a até FAVOR_ESCORT_RANGE de quem pediu por `count` minutos;
//   - socorro: quem está avariado no mar pede, e o ajudante para do lado dele
//     por FAVOR_RESCUE_HOLD: o barco volta com FAVOR_RESCUE_HP_PCT da vida.
// Reputação: +1 para quem cumpre, -1 para quem aceita e deixa o prazo
// estourar, desiste, ou cancela um pedido que alguém já aceitou.

#define FAVOR_MIN_REWARD 100                 // $1
#define FAVOR_DELIVERY_MAX 50                // peixes numa entrega
#define FAVOR_ESCORT_MAX_MIN 15              // minutos numa escolta
#define FAVOR_DELIVERY_TIME (20 * 60 * TICK_HZ)
#define FAVOR_RESCUE_TIME (10 * 60 * TICK_HZ)
#define FAVOR_ESCORT_EXTRA (5 * 60 * TICK_HZ) // tempo para o ajudante chegar
#define FAVOR_ESCORT_RANGE 30
#define FAVOR_RESCUE_RANGE 2
#define FAVOR_RESCUE_HOLD (5 * TICK_HZ)
#define FAVOR_RESCUE_HP_PCT 50
#define FAVOR_SEND_EVERY (2 * TICK_HZ)
#define NPC_TAKE_FAVORS 1                    // pescadores NPC aceitam entregas que ninguém pegou
#define NPC_FAVOR_WAIT (2 * 60 * TICK_HZ)    // depois de 2 min no quadro
#define NPC_FAVOR_RANGE 300                  // se estiverem a até 300 células do balcão

// O slot de quem está jogando com esse perfil, ou -1 (fora do jogo).
static int slot_of_profile(int profile) {
    for (int i = 0; i < HUMAN_SLOTS; i++)
        if (is_human(&g.players[i]) && g.players[i].profile == profile) return i;
    return -1;
}

// Slot do ajudante agora (gente ou NPC), ou -1 se ele não está no jogo.
static int favor_helper_slot(const favor_t *f) {
    if (f->helper_npc >= 0) {
        const player_t *p = &g.players[f->helper_npc];
        return p->state == SLOT_PLAYING && p->ai ? f->helper_npc : -1;
    }
    return f->helper >= 0 ? slot_of_profile(f->helper) : -1;
}

static void save_profile(int profile) { storage_save(profile, &g.profiles[profile]); }

// Avisa alguém do favor, se estiver jogando (quem está fora vê o quadro quando voltar).
static void favor_event(int profile, uint8_t ev, const favor_t *f, uint16_t as_helper) {
    int s = slot_of_profile(profile);
    if (s >= 0) send_event(s, ev, f->kind, as_helper, f->reward);
}

static void favor_close(favor_t *f) {
    f->kind = 0;
    g.favors_dirty = 1;
}

// A garantia volta para quem pediu.
static void favor_refund(favor_t *f) {
    profile_t *pr = &g.profiles[f->poster];
    pr->escrow -= f->reward;
    pr->money += f->reward;
    save_profile(f->poster);
}

// A garantia vai para o ajudante. Gente ganha reputação; NPC só o dinheiro.
static void favor_pay(favor_t *f, int done) {
    profile_t *poster = &g.profiles[f->poster];
    poster->escrow -= f->reward;
    save_profile(f->poster);
    if (f->helper_npc >= 0) {
        prof(&g.players[f->helper_npc])->money += f->reward;
        return;
    }
    profile_t *h = &g.profiles[f->helper];
    h->money += f->reward;
    if (done) h->reputation++, h->favors_done++;
    save_profile(f->helper);
}

static void favor_done(favor_t *f) {
    g.favors_done++;
    if (f->helper_npc >= 0) g.favors_by_npc++;
    favor_pay(f, 1);
    favor_event(f->poster, EV_FAVOR_DONE, f, 0);
    if (f->helper >= 0) favor_event(f->helper, EV_FAVOR_DONE, f, 1);
    favor_close(f);
    send_rank(-1);
}

static favor_t *favor_posted_by(int profile) {
    for (int i = 0; i < FAVOR_MAX; i++)
        if (g.favors[i].kind && g.favors[i].poster == profile) return &g.favors[i];
    return 0;
}

static favor_t *favor_helped_by(int profile) {
    for (int i = 0; i < FAVOR_MAX; i++)
        if (g.favors[i].kind && g.favors[i].helper == profile) return &g.favors[i];
    return 0;
}

static favor_t *favor_helped_by_npc(int slot) {
    for (int i = 0; i < FAVOR_MAX; i++)
        if (g.favors[i].kind && g.favors[i].helper_npc == slot) return &g.favors[i];
    return 0;
}

// O balcão em (x, y), ou -1 (a vila saiu da lista de descobertas).
static int market_at(int x, int y) {
    for (int id = 0; id < market_count(); id++) {
        int mx, my;
        market_pos(id, &mx, &my);
        if (mx == x && my == y) return id;
    }
    return -1;
}

static void favor_post(int slot, uint8_t kind, uint8_t a, uint8_t count, uint32_t reward) {
    player_t *p = &g.players[slot];
    profile_t *pr = prof(p);
    uint8_t err = 0;
    favor_t f = {.kind = kind, .state = FAVOR_OPEN, .poster = (int16_t)p->profile, .helper = -1, .helper_npc = -1,
                 .reward = reward, .posted = g.tick, .x = p->x, .y = p->y};
    if (kind == FAVOR_DELIVERY) {
        if (!at_shop(p)) err = FAVOR_ERR_PLACE;
        else if (a >= FISH_COUNT || count < 1 || count > FAVOR_DELIVERY_MAX) err = FAVOR_ERR_INVALID;
        f.species = a, f.count = count;
        f.deadline = g.tick + FAVOR_DELIVERY_TIME;
        int mx, my;
        market_pos(market_near(p), &mx, &my);
        f.x = mx, f.y = my; // o balcão, não o barco
    } else if (kind == FAVOR_ESCORT) {
        if (!at_shop(p)) err = FAVOR_ERR_PLACE;
        else if (a < 1 || a > FAVOR_ESCORT_MAX_MIN) err = FAVOR_ERR_INVALID;
        f.count = a;
        f.deadline = g.tick + (uint32_t)a * 60 * TICK_HZ + FAVOR_ESCORT_EXTRA;
    } else if (kind == FAVOR_RESCUE) {
        if (hp(p) > 0 || at_shop(p)) err = FAVOR_ERR_PLACE; // no cais é só consertar
        f.deadline = g.tick + FAVOR_RESCUE_TIME;
    } else {
        err = FAVOR_ERR_INVALID;
    }
    favor_t *free_slot = 0;
    for (int i = 0; i < FAVOR_MAX && !free_slot; i++)
        if (!g.favors[i].kind) free_slot = &g.favors[i];
    if (!err && favor_posted_by(p->profile)) err = FAVOR_ERR_HAS_ONE;
    if (!err && (reward < FAVOR_MIN_REWARD || reward > pr->money)) err = FAVOR_ERR_MONEY;
    if (!err && !free_slot) err = FAVOR_ERR_FULL;
    if (err) { send_event(slot, EV_FAVOR_REFUSED, err, 0, 0); return; }
    pr->money -= reward;
    pr->escrow += reward;
    save(p);
    *free_slot = f;
    g.favors_dirty = 1;
    g.favors_posted++;
    send_event(slot, EV_FAVOR_POSTED, kind, 0, reward);
    send_rank(-1);
}

static void favor_take(int slot, uint8_t index) {
    player_t *p = &g.players[slot];
    favor_t *f = index < FAVOR_MAX ? &g.favors[index] : 0;
    if (!f || !f->kind || f->state != FAVOR_OPEN || f->poster == p->profile || favor_helped_by(p->profile)) {
        send_event(slot, EV_FAVOR_REFUSED, FAVOR_ERR_TAKE, 0, 0);
        return;
    }
    f->state = FAVOR_TAKEN;
    f->helper = (int16_t)p->profile;
    f->progress = 0;
    g.favors_dirty = 1;
    favor_event(f->poster, EV_FAVOR_TAKEN, f, 0);
    send_event(slot, EV_FAVOR_TAKEN, f->kind, 1, f->reward);
}

// Quem pediu cancela (antes de aceitarem: a garantia volta; depois: vai para
// o ajudante e quem pediu perde reputação). Quem aceitou desiste: o favor
// volta para o quadro e ele perde reputação.
static void favor_cancel(int slot, uint8_t index) {
    player_t *p = &g.players[slot];
    favor_t *f = index < FAVOR_MAX ? &g.favors[index] : 0;
    if (!f || !f->kind) return;
    if (f->poster == p->profile) {
        if (f->state == FAVOR_OPEN) {
            favor_refund(f);
        } else {
            favor_pay(f, 0);
            g.profiles[f->poster].reputation--;
            save_profile(f->poster);
            if (f->helper >= 0) favor_event(f->helper, EV_FAVOR_CANCELLED, f, 1);
        }
        send_event(slot, EV_FAVOR_CANCELLED, f->kind, 0, f->reward);
        favor_close(f);
        send_rank(-1);
    } else if (f->helper == p->profile) {
        prof(p)->reputation--;
        save(p);
        f->state = FAVOR_OPEN, f->helper = -1, f->progress = 0;
        g.favors_dirty = 1;
        send_event(slot, EV_FAVOR_CANCELLED, f->kind, 1, f->reward);
        favor_event(f->poster, EV_FAVOR_CANCELLED, f, 1);
    }
}

// O ajudante de uma entrega chegou num balcão: se é o do favor e tem os
// peixes, entrega. Os peixes vão para o porão de quem pediu (se estiver
// jogando e couber); o resto é vendido ali e o dinheiro vai para ele.
static void favor_try_deliver(int slot) {
    player_t *p = &g.players[slot];
    favor_t *f = p->ai ? favor_helped_by_npc(slot) : favor_helped_by(p->profile);
    if (!f || f->kind != FAVOR_DELIVERY || f->state != FAVOR_TAKEN || !at_shop(p)) return;
    int id = market_near(p), mx, my;
    market_pos(id, &mx, &my);
    if (mx != f->x || my != f->y || prof(p)->hold[f->species] < f->count) return;
    prof(p)->hold[f->species] -= f->count;
    profile_t *poster = &g.profiles[f->poster];
    int ps = slot_of_profile(f->poster);
    int room = ps >= 0 ? g.players[ps].capacity - hold_count(&g.players[ps]) : 0;
    int keep = room < 0 ? 0 : room < f->count ? room : f->count;
    poster->hold[f->species] += (uint16_t)keep;
    int rest = f->count - keep;
    if (rest) {
        poster->money += price_cents(market_get(id), f->species) * (uint32_t)rest;
        market_sold(market_get(id), f->species, (uint32_t)rest);
    }
    favor_done(f);
}

// O ajudante NPC sai do quadro (largou a viagem ou foi embora): o favor volta a ficar aberto.
static void favor_release_npc(favor_t *f) {
    f->state = FAVOR_OPEN, f->helper_npc = -1, f->progress = 0;
    g.favors_dirty = 1;
}

static void npc_deliver(int slot, int shop, int x, int y); // na seção dos NPCs

// Entrega aberta há NPC_FAVOR_WAIT: um NPC que já tem os peixes, perto do
// balcão e sem outro favor, aceita e vai levar.
static void favor_npc_take(favor_t *f) {
    int shop = market_at(f->x, f->y);
    if (shop < 0) return;
    for (int slot = HUMAN_SLOTS; slot < MAX_PLAYERS; slot++) {
        player_t *p = &g.players[slot];
        if (p->state != SLOT_PLAYING || !p->ai || is_pirate(slot) || favor_helped_by_npc(slot)) continue;
        if (prof(p)->hold[f->species] < f->count || cheb(p->x - f->x, p->y - f->y) > NPC_FAVOR_RANGE) continue;
        f->state = FAVOR_TAKEN;
        f->helper_npc = (int16_t)slot;
        g.favors_dirty = 1;
        favor_event(f->poster, EV_FAVOR_TAKEN, f, 0);
        npc_deliver(slot, shop, f->x, f->y);
        return;
    }
}

// Quem pediu afundou: escolta acompanhada falha (a garantia volta).
static void favor_poster_died(int profile) {
    favor_t *f = favor_posted_by(profile);
    if (!f || f->kind != FAVOR_ESCORT || f->state != FAVOR_TAKEN) return;
    favor_refund(f);
    favor_event(f->poster, EV_FAVOR_FAILED, f, 0);
    if (f->helper >= 0) favor_event(f->helper, EV_FAVOR_FAILED, f, 1);
    favor_close(f);
}

static void favor_expire(favor_t *f) {
    g.favors_expired++;
    favor_refund(f);
    if (f->state == FAVOR_TAKEN && f->helper >= 0) {
        g.profiles[f->helper].reputation--;
        save_profile(f->helper);
        favor_event(f->helper, EV_FAVOR_EXPIRED, f, 1);
    }
    favor_event(f->poster, EV_FAVOR_EXPIRED, f, 0);
    favor_close(f);
}

// Todo tick: prazos, escolta e socorro andando, NPCs pegando entregas.
static void update_favors(void) {
    for (int i = 0; i < FAVOR_MAX; i++) {
        favor_t *f = &g.favors[i];
        if (!f->kind) continue;
        if (g.tick >= f->deadline) { favor_expire(f); continue; }
        int ps = slot_of_profile(f->poster);
        if (f->kind == FAVOR_RESCUE && (ps < 0 || hp(&g.players[ps]) > 0)) {
            // Saiu do jogo, afundou ou consertou de outro jeito: não precisa mais.
            favor_refund(f);
            favor_event(f->poster, EV_FAVOR_CANCELLED, f, 0);
            if (f->helper >= 0) favor_event(f->helper, EV_FAVOR_CANCELLED, f, 1);
            favor_close(f);
            continue;
        }
        if (f->state == FAVOR_OPEN) {
            if (NPC_TAKE_FAVORS && f->kind == FAVOR_DELIVERY && g.tick - f->posted >= NPC_FAVOR_WAIT && g.tick % TICK_HZ == 0)
                favor_npc_take(f);
            continue;
        }
        int hs = favor_helper_slot(f);
        if (f->helper_npc >= 0 && (hs < 0 || npc_of(hs)->phase != NPC_RETURNING)) { favor_release_npc(f); continue; }
        if (hs < 0) continue; // ajudante fora do jogo: o prazo continua correndo
        const player_t *h = &g.players[hs];
        if (f->kind == FAVOR_DELIVERY) {
            favor_try_deliver(hs);
        } else if (f->kind == FAVOR_ESCORT) {
            if (ps < 0) continue;
            const player_t *p = &g.players[ps];
            if (!at_shop(p) && cheb(p->x - h->x, p->y - h->y) <= FAVOR_ESCORT_RANGE) f->progress++;
            if (f->progress >= (uint32_t)f->count * 60 * TICK_HZ) favor_done(f);
        } else if (f->kind == FAVOR_RESCUE) {
            player_t *p = &g.players[ps];
            if (cheb(p->x - h->x, p->y - h->y) <= FAVOR_RESCUE_RANGE && h->vel == 0) f->progress++;
            else f->progress = 0;
            if (f->progress >= FAVOR_RESCUE_HOLD) {
                prof(p)->damage = (uint16_t)(hp_max(p) - hp_max(p) * FAVOR_RESCUE_HP_PCT / 100);
                update_stats(p); // sai da avaria
                save(p);
                favor_done(f);
            }
        }
    }
}

// O quadro inteiro, para um jogador (cada um recebe a própria reputação).
static void send_favors(int slot) {
    if (slot < 0) {
        for (int i = 0; i < HUMAN_SLOTS; i++)
            if (is_human(&g.players[i])) send_favors(i);
        return;
    }
    writer_t w = writer(out, sizeof out);
    put_u8(&w, S_FAVORS);
    put_i16(&w, prof(&g.players[slot])->reputation);
    size_t count_at = w.len;
    put_u8(&w, 0);
    uint8_t n = 0;
    for (int i = 0; i < FAVOR_MAX; i++) {
        const favor_t *f = &g.favors[i];
        if (!f->kind) continue;
        uint32_t left = f->deadline > g.tick ? (f->deadline - g.tick) / TICK_HZ : 0;
        uint32_t need = f->kind == FAVOR_ESCORT ? (uint32_t)f->count * 60 * TICK_HZ : FAVOR_RESCUE_HOLD;
        uint32_t pct = f->kind == FAVOR_DELIVERY ? 0 : f->progress * 100 / need;
        int ps = slot_of_profile(f->poster);
        int x = f->x, y = f->y;
        if (f->kind == FAVOR_RESCUE && ps >= 0) x = g.players[ps].x, y = g.players[ps].y; // o barco avariado, onde estiver
        put_u8(&w, (uint8_t)i);
        put_u8(&w, f->kind);
        put_u8(&w, f->state);
        put_u8(&w, f->species);
        put_u8(&w, f->count);
        put_u32(&w, f->reward);
        put_u16(&w, (uint16_t)(left > 0xFFFF ? 0xFFFF : left));
        put_u16(&w, (uint16_t)x);
        put_u16(&w, (uint16_t)y);
        put_u8(&w, (uint8_t)(pct > 100 ? 100 : pct));
        put_i16(&w, g.profiles[f->poster].reputation);
        put_name(&w, g.profiles[f->poster].name);
        if (f->helper_npc >= 0) {
            put_u8(&w, FAVOR_HELPER_NPC);
            put_name(&w, prof(&g.players[f->helper_npc])->name);
        } else if (f->helper >= 0) {
            put_u8(&w, FAVOR_HELPER_PERSON);
            put_name(&w, g.profiles[f->helper].name);
        } else {
            put_u8(&w, FAVOR_HELPER_NONE);
            put_name(&w, "");
        }
        n++;
    }
    w.buf[count_at] = n;
    send_w(slot, &w);
}

// Servidor reiniciou: os favores (que só ficam na memória) se perderam, então
// a garantia de cada perfil volta para o dinheiro dele.
static void favors_refund_all_at_boot(void) {
    for (int i = 0; i < MAX_PROFILES; i++) {
        profile_t *pr = &g.profiles[i];
        if (!pr->used || !pr->escrow) continue;
        pr->money += pr->escrow;
        pr->escrow = 0;
        save_profile(i);
    }
}

// --- API --------------------------------------------------------------------

void game_init(uint32_t seed, uint32_t random_seed, game_send_fn send) {
    memset(&g, 0, sizeof g);
    g.seed = seed;
    g.rng = random_seed ? random_seed : 0x9E3779B9u;
    g.send = send;
    chunks_init(seed);
    for (int i = 0; i < PROBE_COUNT; i++)
        g.probe_sum[i] = world_region_checksum(PORT_RX + PROBES[i][0], PORT_RY + PROBES[i][1], seed);
    g.safe_zones[ZONE_PORT] = (safe_zone_t){PORT_X, PORT_Y, PORT_RADIUS + 14};
    market_init(&g.port_market, DOCK_X, DOCK_Y, world_region_biome(PORT_RX, PORT_RY, seed));
    // As 5x5 regiões em volta do porto já nascem descobertas: o forte precisa
    // saber onde ficam as vilas e a sereia de perto para não cair em cima.
    for (int ry = PORT_RY - 2; ry <= PORT_RY + 2; ry++)
        for (int rx = PORT_RX - 2; rx <= PORT_RX + 2; rx++) struct_resolve(rx, ry);
    place_armory();
    new_catalog();
    storage_load_all(g.profiles, MAX_PROFILES);
    favors_refund_all_at_boot();
    update_schools();
    g.next_event = EVENT_FIRST + rnd_below(EVENT_FIRST);
    g.ghost = -1;
    g.next_boss = BOSS_FIRST + rnd_below(BOSS_FIRST);
    for (int k = 1; k < BOSS_COUNT; k++) brain_init(&g.boss_brain[k], BOSS_MOVES[k].count, g.seed ^ (0xB055u * (uint32_t)k));
    brain_init(&g.pirate_brain, PIRATE_ARMS, g.seed ^ 0xB0A7u);
    g.next_pirate = PIRATE_FIRST;
    g.weather.ends = WEATHER_FIRST + rnd_below(WEATHER_FIRST); // começa limpo
}

int game_connect(void) {
    for (int i = 0; i < HUMAN_SLOTS; i++) { // os slots do fim são dos NPCs
        if (g.players[i].state == SLOT_FREE) {
            g.players[i] = (player_t){.state = SLOT_CONNECTED};
            return i;
        }
    }
    return -1;
}

void game_disconnect(int slot) {
    if (slot < 0 || slot >= HUMAN_SLOTS) return;
    player_t *p = &g.players[slot];
    int was_playing = p->state == SLOT_PLAYING;
    g.boss.dmg[slot] = 0; // o próximo a usar o slot não herda o dano no boss
    if (was_playing) save(p);
    p->state = SLOT_FREE;
    if (was_playing) send_rank(-1);
}

void game_receive(int slot, const uint8_t *data, size_t len) {
    if (slot < 0 || slot >= HUMAN_SLOTS || len < 1) return;
    player_t *p = &g.players[slot];
    if (p->state == SLOT_CONNECTED) {
        if (data[0] == C_JOIN) join(slot, data + 1, len - 1);
        return;
    }
    if (p->state != SLOT_PLAYING) return;
    switch (data[0]) {
    case C_INPUT:
        if (len < 3) return;
        p->dx = (int8_t)data[1] > 0 ? 1 : (int8_t)data[1] < 0 ? -1 : 0;
        p->dy = (int8_t)data[2] > 0 ? 1 : (int8_t)data[2] < 0 ? -1 : 0;
        p->steer_mode = 0;
        break;
    case C_STEER:
        if (len < 3) return;
        p->throttle = (int8_t)data[1] < -127 ? -127 : (int8_t)data[1];
        p->rudder = (int8_t)data[2] < -127 ? -127 : (int8_t)data[2];
        p->steer_mode = 1;
        break;
    case C_SELL:
        if (len < 2 || (data[1] >= FISH_COUNT && data[1] != FISH_NONE)) return;
        sell(slot, data[1]);
        break;
    case C_EQUIP:
        if (len >= 2) equip(slot, data[1]);
        break;
    case C_DISCARD:
        if (len >= 2) discard(slot, data[1]);
        break;
    case C_UPGRADE:
        if (len >= 2) upgrade(slot, data[1]);
        break;
    case C_REPAIR:
        repair(slot);
        break;
    case C_FIRE:
        if (len >= 5) fire(slot, data[1] | data[2] << 8, data[3] | data[4] << 8);
        break;
    case C_MERC:
        mercenary(slot);
        break;
    case C_MERMAID:
        if (len >= 2) mermaid(slot, data[1]);
        break;
    case C_COMBINE:
        if (len >= 3) combine(slot, data[1], data[2]);
        break;
    case C_BUY:
        if (len >= 3) buy(slot, data[1], data[2]);
        break;
    case C_DELIVER:
        deliver(slot);
        break;
    case C_WAYPOINT:
        if (len >= 6) set_waypoint(slot, data[1], data[2] | data[3] << 8, data[4] | data[5] << 8);
        break;
    case C_FAVOR_POST:
        if (len >= 8)
            favor_post(slot, data[1], data[2], data[3],
                       (uint32_t)data[4] | (uint32_t)data[5] << 8 | (uint32_t)data[6] << 16 | (uint32_t)data[7] << 24);
        break;
    case C_FAVOR_TAKE:
        if (len >= 2) favor_take(slot, data[1]);
        break;
    case C_FAVOR_CANCEL:
        if (len >= 2) favor_cancel(slot, data[1]);
        break;
    }
}

void game_save_all(void) {
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (is_human(&g.players[i])) save(&g.players[i]);
}

size_t game_chunks(void) { return chunks_count(); }

// --- o que os agentes estão pensando (rota /agentes) ----------------------------
//
// Um retrato só de leitura dos cérebros, para estudar e para o painel do
// servidor de teste. Cada cérebro vai com o mesmo formato:
//   "medias": a média de cada braço (na unidade da recompensa dele),
//   "vezes": quantas vezes cada braço foi jogado,
//   "epsilon": a chance de explorar agora (0 a 1), "melhor": o braço de maior média.
// Unidades: NPC em reais por minuto de viagem; pirata em reais por caçada;
// boss em pontos (10 × dano dado menos o dano levado, por golpe).

static const char *NPC_STRATEGY_NAMES[NPC_STRATEGIES] = {"perto de casa", "caça cardume", "estoque cheio", "vende na vila"};
static const char *NPC_PHASE_NAMES[] = {"indo", "pescando", "voltando"};
static const char *PIRATE_ARM_NAMES[PIRATE_ARMS] = {"o mais rico", "o mais fraco", "o mais sozinho"};
static const char *PIRATE_PHASE_NAMES[] = {"rondando", "caçando", "saqueando", "fugindo"};
static const char *BOSS_NAMES[BOSS_COUNT] = {"", "Megalodon", "Kraken", "Cthulhu"};
static const char *BMOVE_NAMES[] = {"", "investida", "mergulho", "frenesi", "tentáculos", "disparada",
                                    "tinta", "redemoinho", "anel", "chamado", "olhar"};
static const char *BSTAGE_NAMES[] = {"", "chegando", "avisando", "batendo", "descansando"};

// Um escritor de texto que nunca passa do fim do buffer (o que não cabe some).
typedef struct {
    char *buf;
    size_t cap, len;
} json_t;

static void jput(json_t *j, const char *fmt, ...) {
    if (j->len + 1 >= j->cap) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(j->buf + j->len, j->cap - j->len, fmt, ap);
    va_end(ap);
    if (n > 0) j->len = j->len + (size_t)n < j->cap ? j->len + (size_t)n : j->cap - 1;
}

// Um texto entre aspas, com " e \ escapados (os nomes já são validados, mas não custa).
static void jstr(json_t *j, const char *s) {
    jput(j, "\"");
    for (; *s; s++) jput(j, *s == '"' || *s == '\\' ? "\\%c" : "%c", *s);
    jput(j, "\"");
}

// Um cérebro: medias (divididas por `unit` para virar reais ou pontos), vezes, epsilon e melhor.
static void jbrain(json_t *j, const brain_t *b, int unit) {
    jput(j, "\"medias\":[");
    for (int k = 0; k < b->arms; k++) jput(j, "%s%.2f", k ? "," : "", (double)b->value[k] / unit);
    jput(j, "],\"vezes\":[");
    for (int k = 0; k < b->arms; k++) jput(j, "%s%u", k ? "," : "", b->tries[k]);
    jput(j, "],\"epsilon\":%.3f,\"melhor\":%d,\"explorou\":%d", b->epsilon / 1000.0, brain_best(b), b->explored);
}

// Uma lista de nomes em JSON.
static void jnames(json_t *j, const char *key, const char *const *names, int n) {
    jput(j, "\"%s\":[", key);
    for (int k = 0; k < n; k++) {
        if (k) jput(j, ",");
        jstr(j, names[k]);
    }
    jput(j, "]");
}

size_t game_agents_json(char *buf, size_t cap) {
    json_t j = {.buf = buf, .cap = cap};
    if (cap) buf[0] = 0;
    jput(&j, "{\"tick\":%u,", g.tick);

    // Pescadores NPC: cada um tem o seu cérebro.
    jnames(&j, "estrategias", NPC_STRATEGY_NAMES, NPC_STRATEGIES);
    jput(&j, ",\"npcs\":[");
    int first = 1;
    for (int slot = HUMAN_SLOTS; slot < MAX_PLAYERS; slot++) {
        const player_t *p = &g.players[slot];
        if (p->state != SLOT_PLAYING || !p->ai || is_pirate(slot)) continue;
        const npc_t *n = npc_of(slot);
        int home = npc_home_shop(n);
        jput(&j, "%s{\"id\":%d,\"nome\":", first ? "" : ",", slot);
        jstr(&j, prof(p)->name);
        jput(&j, ",\"casa\":\"%s\",\"fase\":\"%s\",\"estrategia\":%d,\"dinheiro\":%.2f,\"porao\":%d,\"vida\":%d,",
             home > 0 ? "vila" : "porto", NPC_PHASE_NAMES[n->phase], n->brain.current, prof(p)->money / 100.0,
             hold_count(p), hp(p) * 100 / hp_max(p));
        jbrain(&j, &n->brain, 100);
        jput(&j, "}");
        first = 0;
    }

    // Piratas: um cérebro só, e os que estão no mar agora.
    jput(&j, "],\"piratas\":{");
    jnames(&j, "jeitos", PIRATE_ARM_NAMES, PIRATE_ARMS);
    jput(&j, ",\"cacadas\":%u,\"afundaram\":%u,\"afundados\":%u,", g.pirate_hunts, g.pirate_kills, g.pirates_sunk);
    jbrain(&j, &g.pirate_brain, 100);
    jput(&j, ",\"no_mar\":[");
    first = 1;
    for (int slot = HUMAN_SLOTS; slot < MAX_PLAYERS; slot++) {
        if (!is_pirate(slot)) continue;
        const player_t *p = &g.players[slot];
        const npc_t *n = npc_of(slot);
        jput(&j, "%s{\"id\":%d,\"nome\":", first ? "" : ",", slot);
        jstr(&j, prof(p)->name);
        jput(&j, ",\"fase\":\"%s\",\"jeito\":%d,\"presa\":", PIRATE_PHASE_NAMES[n->phase], n->arm);
        if (n->phase == PIRATE_HUNT && n->prey >= 0) jstr(&j, prof(&g.players[n->prey])->name);
        else jput(&j, "null");
        jput(&j, ",\"porao\":%d,\"vida\":%d}", hold_count(p), hp(p) * 100 / hp_max(p));
        first = 0;
    }

    // Bosses: um cérebro por tipo, e o que está no mar agora (se tiver).
    jput(&j, "]},\"bosses\":[");
    for (int k = 1; k < BOSS_COUNT; k++) {
        const char *moves[BOSS_MOVES_MAX];
        for (int m = 0; m < BOSS_MOVES[k].count; m++) moves[m] = BMOVE_NAMES[BOSS_MOVES[k].m[m].move];
        jput(&j, "%s{\"nome\":", k > 1 ? "," : "");
        jstr(&j, BOSS_NAMES[k]);
        jput(&j, ",");
        jnames(&j, "golpes", moves, BOSS_MOVES[k].count);
        jput(&j, ",");
        jbrain(&j, &g.boss_brain[k], 1);
        jput(&j, "}");
    }
    jput(&j, "],\"boss_agora\":");
    const boss_t *b = &g.boss;
    if (b->kind) {
        jput(&j, "{\"nome\":");
        jstr(&j, BOSS_NAMES[b->kind]);
        jput(&j, ",\"golpe\":\"%s\",\"etapa\":\"%s\",\"fase\":%d,\"vida\":%d,\"golpes_dados\":%u}", BMOVE_NAMES[b->move],
             BSTAGE_NAMES[b->stage], b->phase, b->hp_max ? b->hp * 100 / b->hp_max : 0, b->move_count);
    } else {
        jput(&j, "null");
    }
    jput(&j, "}");
    return j.len;
}

int game_online(void) {
    int n = 0;
    for (int i = 0; i < MAX_PLAYERS; i++) n += is_human(&g.players[i]);
    return n;
}

void game_stats(game_stats_t *out) {
    memset(out, 0, sizeof *out);
    out->tick = g.tick;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        const player_t *p = &g.players[i];
        if (p->state != SLOT_PLAYING) continue;
        if (is_pirate(i)) {
            out->pirates++;
            continue;
        }
        if (p->ai) {
            const npc_t *n = npc_of(i);
            out->npcs++;
            out->npcs_village += n->villager;
            out->npc_money += prof(p)->money;
            out->npc_using[n->brain.current]++;
            out->npc_best[brain_best(&n->brain)]++;
            continue;
        }
        out->online++;
        out->money += prof(p)->money;
        out->hold += (uint32_t)hold_count(p);
    }
    out->pirate_hunts = g.pirate_hunts, out->pirate_kills = g.pirate_kills, out->pirates_sunk = g.pirates_sunk;
    out->pirate_best = g.pirate_brain.arms ? brain_best(&g.pirate_brain) : 0;
    for (int k = 0; k < PIRATE_ARMS; k++) out->pirate_value[k] = g.pirate_brain.value[k];
    out->npc_trips = g.npc_trips;
    out->npc_deaths = g.npc_deaths;
    out->npc_tows = g.npc_tows;
    out->npc_left = g.npc_left;
    out->favors_posted = g.favors_posted, out->favors_done = g.favors_done;
    out->favors_by_npc = g.favors_by_npc, out->favors_expired = g.favors_expired;
    out->sold = g.sold;
    out->earned = g.earned;
    for (int i = 0; i < MAX_SCHOOLS; i++) out->schools += g.schools[i].alive;
    for (int i = 0; i < MAX_PREDATORS; i++) out->predators += g.predators[i].alive;
    out->villages = g.village_count;
    out->stock_regions = g.stock_used;
    out->chunks = chunks_count();
    int n = market_count();
    for (int sp = 0; sp < FISH_COUNT; sp++) {
        uint64_t sum = 0;
        for (int id = 0; id < n; id++) sum += price_cents(market_get(id), sp);
        out->price_port[sp] = price_cents(&g.port_market, sp);
        out->price_avg[sp] = (uint32_t)(sum / (uint64_t)n);
        out->demand_port[sp] = g.port_market.demand[sp];
        int lo = 255, hi = 0;
        for (int id = 0; id < n; id++) {
            int d = market_get(id)->demand[sp];
            if (d < lo) lo = d;
            if (d > hi) hi = d;
        }
        out->demand_min[sp] = (uint8_t)lo, out->demand_max[sp] = (uint8_t)hi;
    }
    // Diferença média de "gosto" (procura - inicial) entre pares de balcões,
    // vizinhos (a menos de DIFFUSE_RANGE) e longe. Em décimos de %.
    uint64_t gap[2] = {0}, pairs[2] = {0};
    for (int a = 0; a < n; a++) {
        int ax, ay;
        market_pos(a, &ax, &ay);
        for (int b = a + 1; b < n; b++) {
            int bx, by;
            market_pos(b, &bx, &by);
            int far = cheb(ax - bx, ay - by) >= DIFFUSE_RANGE;
            const market_t *ma = market_get(a), *mb = market_get(b);
            for (int sp = 0; sp < FISH_COUNT; sp++)
                gap[far] += (uint64_t)iabs((ma->demand[sp] - ma->base[sp]) - (mb->demand[sp] - mb->base[sp]));
            pairs[far] += FISH_COUNT;
        }
    }
    out->demand_gap_near = pairs[0] ? (uint32_t)(gap[0] * 10 / pairs[0]) : 0;
    out->demand_gap_far = pairs[1] ? (uint32_t)(gap[1] * 10 / pairs[1]) : 0;
}

void game_tick(void) {
    g.tick++;
    if (g.tick % STOCK_REGEN_EVERY == 0) regen_stock();
    update_world();
    update_weather();
    update_catalog();
    update_schools();
    for (int i = HUMAN_SLOTS; i < MAX_PLAYERS; i++)
        if (g.players[i].state == SLOT_PLAYING) npc_think(i); // o NPC "aperta as teclas"
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (g.players[i].state == SLOT_PLAYING) update_player(i);
    
    update_shots();
    update_predators();
    update_boss();
    update_drops();
    update_favors();
    if (g.favors_dirty || g.tick % FAVOR_SEND_EVERY == 0) {
        send_favors(-1);
        g.favors_dirty = 0;
    }
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (is_human(&g.players[i])) send_state(i);
    // Mudou o balcão mais perto? Manda os preços dele na hora, sem esperar o
    // segundo virar (chegar na vila e ver o preço do porto confunde).
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (is_human(&g.players[i]) && market_near(&g.players[i]) != g.players[i].market) send_prices(i);

    if (g.tick % TICK_HZ == 0) {
        for (int i = 0; i < MAX_PLAYERS; i++) // vilas e sereias perto de cada barco
            if (g.players[i].state == SLOT_PLAYING) struct_resolve_near(g.players[i].x, g.players[i].y);
        npc_villages();
        pirates_update();
        market_decay();
        send_prices(-1);
        send_marks(-1);
        send_catalogs(); // a contagem até a troca anda
    }
    if (g.tick % DIFFUSE_EVERY == 0) market_diffuse();
    if (g.tick % DEMAND_DRIFT_EVERY == 0) {
        if (g.fixed_demand) market_drift();
        else market_adapt();
    }
    if (g.tick % 50 == 0) send_rank(-1);
    if (g.tick % SAVE_EVERY == 0) game_save_all();
}
