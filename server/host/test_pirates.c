// Teste dos piratas (passo 9 da v1.3): inclui o game.c inteiro para pôr os
// barcos onde quiser e olhar o estado por dentro.
// Cada caso imprime OK ou FALHOU; no fim, "PASSOU" se todos passaram.
//
//   test_pirates
#include <stdio.h>
#include "../components/game/game.c"

static int fails;
static int pirate_infos;   // S_PLAYER com tipo 2 (pirata) que chegaram para o robô
static int sunk_by_pirate; // EV_DIED do robô com um pirata como quem afundou
static int bounties;       // EV_PIRATE_SUNK

static void on_send(int slot, const uint8_t *m, size_t len) {
    if (slot < 0 || len < 3) return;
    if (m[0] == S_PLAYER && len >= 5 && m[3] == 2) pirate_infos++;
    if (m[0] != S_EVENT) return;
    if (m[1] == EV_DIED && is_pirate(m[2])) sunk_by_pirate++;
    if (m[1] == EV_PIRATE_SUNK) bounties++;
}

static void check(int ok, const char *what) {
    printf("%s %s\n", ok ? "OK     " : "FALHOU ", what);
    if (!ok) fails++;
}

static int join_as(const char *name) {
    int slot = game_connect();
    uint8_t m[64];
    size_t nl = strlen(name), p = 0;
    m[p++] = C_JOIN, m[p++] = PROTOCOL_VERSION, m[p++] = (uint8_t)nl;
    memcpy(m + p, name, nl), p += nl;
    m[p++] = 8;
    memcpy(m + p, "senha123", 8), p += 8;
    game_receive(slot, m, p);
    return slot;
}

static void ticks(int n) {
    for (int i = 0; i < n; i++) game_tick();
}

// Mar fundo bem aberto (60 células de água funda em volta, sem zona segura),
// a `r0` células ou mais do porto.
static int find_open_sea(int r0, int *ox, int *oy) {
    for (int r = r0; r < 4000; r += 11)
        for (int k = -r; k <= r; k += 13)
            for (int side = 0; side < 4; side++) {
                int x = PORT_X + (side == 0 ? -r : side == 1 ? r : k), y = PORT_Y + (side == 2 ? -r : side == 3 ? r : k);
                int ok = !in_safe_zone(x, y);
                for (int dy = -60; dy <= 60 && ok; dy += 3)
                    for (int dx = -60; dx <= 60 && ok; dx += 3) ok = tile(x + dx, y + dy) == TILE_DEEP && !in_safe_zone(x + dx, y + dy);
                if (ok) return *ox = x, *oy = y, 1;
            }
    return 0;
}

static void put_boat(player_t *p, int x, int y) {
    p->x = x, p->y = y, p->vel = 0, p->speed_q = 0, p->dx = p->dy = 0;
    prof(p)->damage = 0;
    update_stats(p);
}

// Tira todo pirata e todo NPC do mar, e nada nasce sozinho.
static void clear_sea(void) {
    for (int s = HUMAN_SLOTS; s < MAX_PLAYERS; s++) g.players[s].state = SLOT_FREE;
    for (int i = 0; i < MAX_PREDATORS; i++) g.predators[i].alive = 0;
    for (int i = 0; i < MAX_DROPS; i++) g.drops[i].alive = 0;
    for (int i = 0; i < MAX_SHOTS; i++) g.shots[i].alive = 0;
    g.next_shark = g.next_pirate = g.tick + 9999999;
}

static int count_pirates(void) {
    int n = 0;
    for (int s = HUMAN_SLOTS; s < MAX_PLAYERS; s++) n += is_pirate(s);
    return n;
}

static int first_pirate(void) {
    for (int s = HUMAN_SLOTS; s < MAX_PLAYERS; s++)
        if (is_pirate(s)) return s;
    return -1;
}

int main(void) {
    game_init(1337, 42, on_send);
    int slot = join_as("robo1");
    player_t *p = &g.players[slot];
    g.next_boss = 999999, g.next_event = 999999; // boss e eventos não atrapalham
    int ox = 0, oy = 0;
    check(find_open_sea(PIRATE_MIN_PORT + 40, &ox, &oy), "achou mar aberto longe do porto para o teste");

    // --- nascer ---
    // Perto do porto não nasce pirata; longe, nasce um, fora da tela.
    clear_sea();
    put_boat(p, PORT_X, PORT_Y);
    g.next_pirate = g.tick;
    ticks(3 * TICK_HZ);
    check(count_pirates() == 0, "perto do porto não nasce pirata");
    put_boat(p, ox, oy);
    pirate_infos = 0;
    ticks(2 * TICK_HZ);
    int pi = first_pirate();
    check(count_pirates() == 1, "longe do porto nasce um pirata");
    check(pi >= 0 && cheb(g.players[pi].x - p->x, g.players[pi].y - p->y) > VIEW_RADIUS, "ele nasce fora da tela");
    check(pirate_infos >= 1, "o cliente fica sabendo que é pirata (S_PLAYER tipo 2)");
    check(pi >= 0 && weapon(&g.players[pi]) && hold_count(&g.players[pi]) >= PIRATE_CARGO_MIN, "tem canhão e saque no porão");
    ticks(5 * TICK_HZ);
    check(count_pirates() == 1, "só um por vez (espera PIRATE_RESPAWN)");
    check(pi >= 0 && g.players[pi].speed > BASE_SPEED && !is_prey(&g.players[pi]),
          "barco do pirata um nível acima: mais rápido que o de fábrica e fora da mira do tubarão");

    // --- os NPCs de vila deixam slots para os piratas ---
    clear_sea();
    put_boat(p, PORT_X, PORT_Y);
    game_village_npcs(NPC_MAX); // vilas querendo todos os slots
    ticks(90 * TICK_HZ);
    check(free_npc_slots() == NPC_PIRATE_SLOTS, "vila cheia de NPC: os últimos 4 slots ficam livres para os piratas");
    game_village_npcs(0);

    // --- escolher a presa ---
    // Três NPCs perto do pirata: um rico, um machucado e um longe dos outros.
    clear_sea();
    put_boat(p, ox + 30, oy + 30); // o robô longe do pirata (fora do faro de 40)
    int pr_ = pirate_spawn(ox, oy);
    int rich = npc_spawn(DOCK_X, DOCK_Y, 0), weak = npc_spawn(DOCK_X, DOCK_Y, 0), alone = npc_spawn(DOCK_X, DOCK_Y, 0);
    put_boat(&g.players[rich], ox + 10, oy);
    put_boat(&g.players[weak], ox + 12, oy + 2);
    put_boat(&g.players[alone], ox - 25, oy - 25);
    prof(&g.players[rich])->money = 900000;
    prof(&g.players[weak])->money = 0, prof(&g.players[alone])->money = 0;
    prof(&g.players[weak])->damage = (uint16_t)(hp_max(&g.players[weak]) - 10);
    update_stats(&g.players[weak]);
    const player_t *pp = &g.players[pr_];
    check(pirate_pick(pp, PIRATE_RICH) == rich, "jeito \"rico\": escolhe o barco com mais dinheiro");
    check(pirate_pick(pp, PIRATE_WEAK) == weak, "jeito \"fraco\": escolhe o barco com menos vida");
    check(pirate_pick(pp, PIRATE_ALONE) == alone, "jeito \"sozinho\": escolhe o barco mais longe dos outros");
    pirate_start_hunt(pr_);
    int prey_npc = npc_of(pr_)->prey;
    check(prey_npc >= 0 && npc_should_return(prey_npc, npc_of(prey_npc)), "pescador NPC caçado por pirata volta para casa");

    // --- caçar, afundar e pegar a bag ---
    clear_sea();
    put_boat(p, ox, oy);
    for (int i = 0; i < FISH_COUNT; i++) prof(p)->hold[i] = 0;
    prof(p)->hold[2] = 10; // 10 caranguejos no porão do robô
    pr_ = pirate_spawn(ox + 15, oy);
    int pirate_hold0 = hold_count(&g.players[pr_]);
    int hp0 = hp(p);
    uint32_t hunts0 = g.pirate_hunts;
    ticks(2 * TICK_HZ);
    check(npc_of(pr_)->phase == PIRATE_HUNT && npc_of(pr_)->prey == slot, "vendo o robô, o pirata começa a caçada");
    int hit_by_pirate = 0;
    for (int t = 0; t < 30 * TICK_HZ && !hit_by_pirate; t++) {
        game_tick();
        hit_by_pirate = hp(p) < hp0;
    }
    check(hit_by_pirate, "chega perto e acerta o canhão");
    int d_end = cheb(g.players[pr_].x - p->x, g.players[pr_].y - p->y);
    check(d_end > 1 && d_end <= PIRATE_KEEP + 6, "fica rodeando a umas 8 células, sem encostar");

    // Deixa o robô por um fio: o próximo tiro afunda.
    prof(p)->damage = (uint16_t)(hp_max(p) - 1);
    update_stats(p);
    sunk_by_pirate = 0;
    int ex = p->x, ey = p->y;
    for (int t = 0; t < 30 * TICK_HZ && !sunk_by_pirate; t++) {
        game_tick();
        if (!sunk_by_pirate) ex = p->x, ey = p->y; // o robô anda um pouco com a inércia
    }
    check(sunk_by_pirate == 1, "o pirata afunda o robô (e o robô sabe quem foi)");
    check(npc_of(pr_)->phase == PIRATE_LOOT, "depois vai pegar a bag");
    check(bag_near(ex, ey), "a bag do robô ficou boiando onde ele afundou");
    ticks(PIRATE_LOOT_TIME + TICK_HZ);
    check(hold_count(&g.players[pr_]) == pirate_hold0 + 10 && !bag_near(ex, ey), "o pirata pega a bag: os 10 peixes vão para o porão dele");
    check(g.pirate_hunts == hunts0 + 1 && npc_of(pr_)->phase == PIRATE_PROWL, "a caçada acaba e ele volta a rondar");
    check(g.pirate_brain.value[npc_of(pr_)->arm] > 0, "o cérebro aprende que essa caçada deu lucro");

    // --- presa na zona segura ---
    clear_sea();
    put_boat(p, PORT_X, PORT_Y);
    pr_ = pirate_spawn(PORT_X + 30, PORT_Y); // perto do porto, de propósito
    npc_of(pr_)->arm = PIRATE_WEAK;
    npc_of(pr_)->phase = PIRATE_HUNT, npc_of(pr_)->prey = (int8_t)slot, npc_of(pr_)->hunt_start = g.tick;
    ticks(2);
    check(npc_of(pr_)->phase == PIRATE_PROWL, "presa na zona segura: o pirata desiste");

    // --- pirata não pesca ---
    clear_sea();
    put_boat(p, ox + 60, oy); // longe do faro dele (40), mas perto o bastante para ele não ir embora
    pr_ = pirate_spawn(ox, oy);
    int h0 = hold_count(&g.players[pr_]);
    ticks(60 * TICK_HZ);
    check(hold_count(&g.players[pr_]) == h0, "rondando 1 min no mar, o pirata não pesca nada");

    // --- ferido, foge e some ---
    clear_sea();
    put_boat(p, ox, oy);
    pr_ = pirate_spawn(ox + 10, oy);
    player_t *pir = &g.players[pr_];
    prof(pir)->damage = (uint16_t)(hp_max(pir) * 80 / 100);
    update_stats(pir);
    int d0 = cheb(pir->x - p->x, pir->y - p->y);
    ticks(2 * TICK_HZ);
    check(npc_of(pr_)->phase == PIRATE_FLEE, "com menos de 30% da vida, o pirata foge");
    ticks(10 * TICK_HZ);
    check(!is_pirate(pr_) || cheb(pir->x - p->x, pir->y - p->y) > d0 + 10, "e se afasta do robô");
    for (int t = 0; t < 120 && is_pirate(pr_); t++) ticks(TICK_HZ);
    check(!is_pirate(pr_), "longe de todo mundo, ele some no horizonte");

    // --- afundar um pirata ---
    clear_sea();
    put_boat(p, ox, oy);
    pr_ = pirate_spawn(ox + 10, oy);
    pir = &g.players[pr_];
    int cargo = hold_count(pir);
    pirate_start_hunt(pr_);
    int arm = npc_of(pr_)->arm;
    int32_t before = g.pirate_brain.value[arm];
    uint32_t money0 = prof(p)->money, sunk0 = g.pirates_sunk;
    bounties = 0;
    int px_ = pir->x, py_ = pir->y;
    shot_t sh = {.alive = 1, .owner = (uint8_t)slot, .damage = 9999, .fx = FX_NONE};
    hit(pr_, &sh);
    check(!is_pirate(pr_) && g.players[pr_].state == SLOT_FREE, "afundado, o pirata sai do mar");
    check(prof(p)->money == money0 + PIRATE_BOUNTY_CENTS && bounties == 1, "quem afundou ganha $80");
    check(g.pirates_sunk == sunk0 + 1, "conta como pirata afundado");
    int bag_fish = 0;
    for (int i = 0; i < MAX_DROPS; i++)
        if (g.drops[i].alive && g.drops[i].loot.kind == LOOT_BAG && cheb(g.drops[i].x - px_, g.drops[i].y - py_) <= 2)
            for (int f = 0; f < FISH_COUNT; f++) bag_fish += g.drops[i].loot.fish[f];
    check(bag_fish == cargo, "ele larga a bag com o saque do porão");
    check(g.pirate_brain.value[arm] < before, "o cérebro aprende que essa caçada deu prejuízo");

    // --- longe de todo mundo, o pirata vai embora ---
    int fx, fy;
    check(find_open_sea(PIRATE_GONE + 100, &fx, &fy), "achou mar aberto a mais de 600 células do porto");
    clear_sea();
    put_boat(p, fx, fy);
    pr_ = pirate_spawn(fx + 10, fy);
    put_boat(p, PORT_X, PORT_Y); // o robô vai para o porto, longe demais
    ticks(TICK_HZ + 1);
    check(!is_pirate(pr_), "sem gente a até 500 células, o pirata vai embora");

    printf(fails ? "\nFALHOU (%d)\n" : "\nPASSOU\n", fails);
    return fails ? 1 : 0;
}
