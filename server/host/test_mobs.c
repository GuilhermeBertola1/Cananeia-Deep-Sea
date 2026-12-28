// Teste do boto-cinza e da água-viva (passo 7 da v1.3): inclui o game.c
// inteiro para pôr os bichos onde quiser e olhar o estado por dentro.
// Cada caso imprime OK ou FALHOU; no fim, "PASSOU" se todos passaram.
//
//   test_mobs
#include <stdio.h>
#include "../components/game/game.c"

static int fails;
static int stings, boto_fines; // eventos que chegaram para o robô
static int stolen_ev, bounty_ev; // peixes roubados e recompensas (passo 8)

static void on_send(int slot, const uint8_t *m, size_t len) {
    if (slot < 0 || len < 3 || m[0] != S_EVENT) return;
    if (m[1] == EV_BITTEN && m[2] == PRED_JELLY) stings++;
    if (m[1] == EV_PREDATOR_KILL && m[2] == PRED_BOTO) boto_fines++;
    if (m[1] == EV_FISH_STOLEN) stolen_ev++;
    if (m[1] == EV_PREDATOR_KILL && m[2] >= PRED_BARRACUDA) bounty_ev++;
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

static void clear_predators(void) {
    for (int i = 0; i < MAX_PREDATORS; i++) g.predators[i].alive = 0;
    g.next_shark = g.tick + 999999; // nada nasce sozinho enquanto o caso roda
}

static void ticks(int n) {
    for (int i = 0; i < n; i++) game_tick();
}

// Uma célula de água funda no bioma pedido, com água funda em volta (para os
// bichos terem onde nadar), em quadrados cada vez maiores em volta do porto.
// Começa longe dele: o que nasceu perto do porto some quando o barco vai para lá.
static int find_biome(uint8_t biome, int *ox, int *oy) {
    for (int r = DESPAWN_RANGE + SPAWN_RANGE + 10; r < 4000; r += 7)
        for (int k = -r; k <= r; k += 9)
            for (int side = 0; side < 4; side++) {
                int x = PORT_X + (side == 0 ? -r : side == 1 ? r : k), y = PORT_Y + (side == 2 ? -r : side == 3 ? r : k);
                if (biome_at(x, y) != biome || in_safe_zone(x, y)) continue;
                int ok = 1;
                for (int dy = -6; dy <= 6 && ok; dy++)
                    for (int dx = -6; dx <= 6 && ok; dx++) ok = tile(x + dx, y + dy) == TILE_DEEP;
                if (ok) return *ox = x, *oy = y, 1;
            }
    return 0;
}

// Uma célula do tipo `want` no bioma pedido, longe do porto, com as `run`
// células a leste dela de raso ou água normal (para o jacaré dar o bote).
// Com run = 0, serve qualquer célula do tipo com um quadrado 3x3 de água.
static int find_tile(uint8_t biome, tile_t want, int run, int *ox, int *oy) {
    for (int r = DESPAWN_RANGE + SPAWN_RANGE + 10; r < 4000; r += 7)
        for (int k = -r; k <= r; k += 3)
            for (int side = 0; side < 4; side++) {
                int x = PORT_X + (side == 0 ? -r : side == 1 ? r : k), y = PORT_Y + (side == 2 ? -r : side == 3 ? r : k);
                if (biome_at(x, y) != biome || tile(x, y) != want || in_safe_zone(x, y)) continue;
                int ok = 1;
                for (int d = 1; d <= run && ok; d++) ok = tile(x + d, y) == TILE_SHALLOW || tile(x + d, y) == TILE_WATER;
                for (int dy = -1; dy <= 1 && ok && !run; dy++)
                    for (int dx = -1; dx <= 1 && ok; dx++) ok = tile_is_water(tile(x + dx, y + dy));
                if (ok) return *ox = x, *oy = y, 1;
            }
    return 0;
}

static void empty_hold(player_t *p) {
    for (int i = 0; i < FISH_COUNT; i++) prof(p)->hold[i] = 0;
}

static void put_boat(player_t *p, int x, int y) {
    p->x = x, p->y = y, p->vel = 0, p->dx = p->dy = 0, p->boto_grudge = 0;
    prof(p)->damage = 0;
    update_stats(p);
}

static int count_kind(uint8_t kind) {
    int n = 0;
    for (int i = 0; i < MAX_PREDATORS; i++) n += g.predators[i].alive && g.predators[i].kind == kind;
    return n;
}

int main(void) {
    game_init(1337, 42, on_send);
    int slot = join_as("robo1");
    player_t *p = &g.players[slot];
    g.next_boss = 999999, g.next_event = 999999; // boss e eventos não atrapalham
    g.next_pirate = 9999999;                    // nem pirata (passo 9)
    int ox = 0, oy = 0;
    check(find_biome(BIOME_OPEN, &ox, &oy), "achou mar aberto para o teste");

    // --- nascer conforme o bioma ---
    // No porto (Baía): botos, nada de água-viva. No mar aberto: água-viva, nada de boto.
    clear_predators();
    put_boat(p, PORT_X, PORT_Y);
    g.next_shark = g.tick;
    ticks(SHARK_RESPAWN * 4 + 1);
    check(count_kind(PRED_BOTO) >= 2, "na Baía nascem botos");
    check(count_kind(PRED_JELLY) == 0, "na Baía não tem água-viva");
    int boto_water = 1;
    for (int i = 0; i < MAX_PREDATORS; i++)
        if (g.predators[i].alive && g.predators[i].kind == PRED_BOTO) boto_water &= tile_is_water(tile(g.predators[i].x, g.predators[i].y));
    check(boto_water, "todo boto está na água");

    put_boat(p, ox, oy);
    ticks(TICK_HZ + 1); // os botos da Baía ficam longe e somem
    check(count_kind(PRED_BOTO) == 0, "longe de todo mundo, os botos somem");
    g.next_shark = g.tick;
    ticks(SHARK_RESPAWN * 2 + 1);
    int jellies = count_kind(PRED_JELLY);
    check(jellies >= JELLY_BLOOM_MIN, "no mar aberto nasce mancha de água-viva");
    check(count_kind(PRED_BOTO) == 0, "no mar aberto não nasce boto");

    // --- boto ---
    clear_predators();
    put_boat(p, ox, oy);
    int b = spawn_pred(PRED_BOTO, ox + 10, oy);
    ticks(5 * TICK_HZ);
    check(g.predators[b].alive && !far_from(g.predators[b].x, g.predators[b].y, p->x, p->y, BOTO_KEEP + 2),
          "o boto vem nadar perto do barco");
    check(boto_helps(p), "boto perto: a pesca andando rende mais");

    // Barco fraco com boto perto não é presa; sem boto, é.
    prof(p)->damage = (uint16_t)(hp_max(p) - 50);
    update_stats(p);
    check(!is_prey(p), "barco fraco com boto do lado: tubarão não caça");
    g.predators[b].alive = 0;
    check(is_prey(p), "sem o boto: vira presa");
    put_boat(p, ox, oy);

    // Pesca: mesma semente, mesmo caminho, com e sem boto. Com boto sai mais peixe.
    int caught[2];
    for (int with = 0; with < 2; with++) {
        clear_predators();
        put_boat(p, ox, oy);
        for (int i = 0; i < FISH_COUNT; i++) prof(p)->hold[i] = 0;
        for (int i = 0; i < MAX_SCHOOLS; i++) g.schools[i].alive = 0;
        g.rng = 12345;
        int s = with ? spawn_pred(PRED_BOTO, ox, oy) : -1;
        int total = 0;
        for (int t = 0; t < 12000; t++) {
            p->dx = (t / 40) % 2 ? 1 : -1, p->dy = 0; // vai e volta
            if (s >= 0) g.predators[s].x = p->x, g.predators[s].y = p->y + 2; // o boto acompanha
            for (int i = 0; i < MAX_SCHOOLS; i++) g.schools[i].alive = 0; // só a pesca andando
            game_tick();
            for (int i = 0; i < FISH_COUNT; i++) total += prof(p)->hold[i], prof(p)->hold[i] = 0;
            stock_cell_t *c = stock_find(p->x, p->y, 0);
            if (c) c->stock = STOCK_MAX; // o estoque não acaba no meio do teste
        }
        caught[with] = total;
    }
    p->dx = 0;
    printf("        pesca andando em 20 min: %d peixes sem boto, %d com boto\n", caught[0], caught[1]);
    check(caught[1] * 100 > caught[0] * 130, "com boto pesca bem mais (perto de +50%)");

    // Tiro no boto: os botos fogem e ficam bravos; matar dá multa e tira reputação.
    clear_predators();
    put_boat(p, ox, oy);
    b = spawn_pred(PRED_BOTO, ox + 2, oy);
    g.predators[b].target = (int8_t)slot;
    shot_t sh = {.alive = 1, .owner = (uint8_t)slot, .damage = 10, .fx = FX_NONE};
    hit_predator(&g.predators[b], &sh);
    check(g.predators[b].alive && g.predators[b].hp == BOTO_HP - 10, "o boto levou o tiro");
    check(p->boto_grudge > g.tick && !boto_helps(p), "quem atira fica malvisto: boto não ajuda mais");
    int d0 = cheb(g.predators[b].x - p->x, g.predators[b].y - p->y);
    ticks(3 * TICK_HZ);
    check(cheb(g.predators[b].x - p->x, g.predators[b].y - p->y) > d0 + 5, "o boto foge de quem atirou");
    ticks(BOTO_FLEE + 2 * TICK_HZ);
    check(g.predators[b].target != slot, "depois de fugir, não segue mais o atirador");

    prof(p)->money = 50000;
    int rep = prof(p)->reputation;
    sh.damage = 100;
    hit_predator(&g.predators[b], &sh);
    check(!g.predators[b].alive, "o boto morreu");
    check(prof(p)->money == 50000 - BOTO_FINE_CENTS, "matar um boto: $100 de multa");
    check(prof(p)->reputation == rep - BOTO_FINE_REP, "e -2 de reputação");
    check(boto_fines == 1, "o atirador fica sabendo da multa");
    prof(p)->money = 3000;
    b = spawn_pred(PRED_BOTO, ox + 2, oy);
    hit_predator(&g.predators[b], &sh);
    check(prof(p)->money == 0, "sem dinheiro para a multa toda: paga o que tem");

    // --- água-viva ---
    clear_predators();
    put_boat(p, ox, oy);
    int j = spawn_pred(PRED_JELLY, ox + 1, oy);
    g.predators[j].expires = 0;
    int hp0 = hp(p);
    stings = 0;
    p->dx = 1; // tenta andar para a frente, com ela sempre na proa
    int max_vel = 0;
    for (int t = 0; t < 25; t++) {
        g.predators[j].x = p->x + 1, g.predators[j].y = p->y;
        game_tick();
        if (t > 0 && p->vel > max_vel) max_vel = p->vel;
    }
    p->dx = 0;
    check(max_vel <= JELLY_SLOW, "encostado na água-viva, o barco fica lento");
    check(stings >= 2, "a água-viva queima de novo a cada 1 s");
    check(hp(p) == hp0 - stings * JELLY_STING, "cada queimadura tira 3 de vida");

    clear_predators();
    put_boat(p, ox, oy);
    j = spawn_pred(PRED_JELLY, ox + 20, oy);
    g.predators[j].expires = 0, g.predators[j].heading = 2; // DIR 2 = leste
    int jx = g.predators[j].x, jy = g.predators[j].y;
    ticks(JELLY_DRIFT_EVERY * 3 + 1);
    check(g.predators[j].x != jx || g.predators[j].y != jy, "a água-viva boia sozinha");
    check(iabs(g.predators[j].x - jx) <= 4 && iabs(g.predators[j].y - jy) <= 4, "devagar: 1 célula a cada 3 s");
    g.predators[j].expires = g.tick + 5;
    ticks(6);
    check(!g.predators[j].alive, "a mancha some no fim da vida");

    j = spawn_pred(PRED_JELLY, ox + 3, oy);
    sh.damage = 10;
    hit_predator(&g.predators[j], &sh);
    check(!g.predators[j].alive, "um tiro mata a água-viva");

    // Na zona segura do porto, água-viva não queima ninguém (nem nasce lá).
    clear_predators();
    put_boat(p, PORT_X, PORT_Y);
    j = spawn_pred(PRED_JELLY, PORT_X + 1, PORT_Y);
    hp0 = hp(p);
    ticks(2 * TICK_HZ);
    check(hp(p) == hp0, "no porto (zona segura), água-viva não queima");

    // --- nascer conforme o bioma (passo 8) ---
    // Recife: barracudas. Mangue: jacarés, no raso. Abismo: orcas.
    struct { uint8_t biome, kind; const char *what; } homes[] = {
        {BIOME_REEF, PRED_BARRACUDA, "no Recife nascem barracudas"},
        {BIOME_MANGROVE, PRED_GATOR, "no Mangue nascem jacarés"},
        {BIOME_ABYSS, PRED_ORCA, "no Abismo nascem orcas"},
    };
    for (int h = 0; h < 3; h++) {
        int hx, hy;
        if (!find_tile(homes[h].biome, TILE_DEEP, 0, &hx, &hy) && !find_tile(homes[h].biome, TILE_WATER, 0, &hx, &hy) &&
            !find_tile(homes[h].biome, TILE_SHALLOW, 0, &hx, &hy)) {
            check(0, homes[h].what);
            continue;
        }
        clear_predators();
        put_boat(p, hx, hy);
        g.next_shark = g.tick;
        ticks(SHARK_RESPAWN * 4 + 1);
        check(count_kind(homes[h].kind) >= 1, homes[h].what);
    }
    int gator_shallow = 1;
    clear_predators();
    {
        int hx, hy;
        find_tile(BIOME_MANGROVE, TILE_SHALLOW, 0, &hx, &hy);
        put_boat(p, hx, hy);
        g.next_shark = g.tick;
        ticks(SHARK_RESPAWN * 4 + 1);
        for (int i = 0; i < MAX_PREDATORS; i++)
            if (g.predators[i].alive && g.predators[i].kind == PRED_GATOR) gator_shallow &= tile(g.predators[i].x, g.predators[i].y) == TILE_SHALLOW;
    }
    check(gator_shallow && count_kind(PRED_GATOR) > 0, "o jacaré nasce no raso");

    // --- barracuda ---
    // Porão vazio: a barracuda não liga para o barco.
    clear_predators();
    put_boat(p, ox, oy);
    empty_hold(p);
    int bc = spawn_pred(PRED_BARRACUDA, ox + 6, oy);
    ticks(3 * TICK_HZ);
    check(g.predators[bc].target < 0, "porão vazio: a barracuda não vem");

    // Com peixe: vem, rouba um por vez e, depois de 3, vai embora.
    prof(p)->hold[0] = 10;
    int hp1 = hp(p);
    stolen_ev = 0;
    ticks(3 * TICK_HZ);
    check(hold_count(p) < 10, "com peixe no porão, a barracuda vem e rouba");
    check(hp(p) == hp1, "a barracuda não tira vida");
    ticks(20 * TICK_HZ);
    check(hold_count(p) == 10 - BARRACUDA_FULL, "cada barracuda rouba no máximo 3 peixes");
    check(stolen_ev == BARRACUDA_FULL, "o barco fica sabendo de cada peixe roubado");
    check(g.predators[bc].target < 0, "satisfeita, a barracuda vai embora");

    // O cardume rouba mais rápido que uma só (cada uma no seu ritmo).
    clear_predators();
    put_boat(p, ox, oy);
    empty_hold(p);
    prof(p)->hold[0] = 20;
    for (int k = 0; k < 4; k++) spawn_pred(PRED_BARRACUDA, ox + 4, oy + k - 2);
    ticks(5 * TICK_HZ);
    check(hold_count(p) <= 20 - 6, "um cardume de 4 rouba bem mais rápido");

    // No porto não rouba.
    clear_predators();
    put_boat(p, PORT_X, PORT_Y);
    prof(p)->hold[0] = 10;
    int pre = hold_count(p);
    bc = spawn_pred(PRED_BARRACUDA, PORT_X + 1, PORT_Y);
    ticks(3 * TICK_HZ);
    check(hold_count(p) == pre, "no porto (zona segura), barracuda não rouba");

    // Afundar uma paga $5.
    clear_predators();
    put_boat(p, ox, oy);
    prof(p)->money = 0;
    bounty_ev = 0;
    bc = spawn_pred(PRED_BARRACUDA, ox + 2, oy);
    sh.damage = 100;
    hit_predator(&g.predators[bc], &sh);
    check(!g.predators[bc].alive && prof(p)->money == BARRACUDA_BOUNTY_CENTS && bounty_ev == 1, "afundar barracuda paga $5");
    empty_hold(p);

    // --- jacaré ---
    int gx, gy;
    check(find_tile(BIOME_MANGROVE, TILE_SHALLOW, GATOR_LUNGE_R + 3, &gx, &gy), "achou raso no Mangue para o jacaré");
    // Longe (6 células): ele fica parado.
    clear_predators();
    put_boat(p, gx + 6, gy);
    int gt = spawn_pred(PRED_GATOR, gx, gy);
    hp1 = hp(p);
    ticks(3 * TICK_HZ);
    check(hp(p) == hp1 && g.predators[gt].x == gx && g.predators[gt].y == gy, "barco longe: o jacaré fica parado");
    // Perto (3 células): bote, uma mordida forte, e volta para o lugar.
    put_boat(p, gx + GATOR_LUNGE_R, gy);
    hp1 = hp(p);
    ticks(5);
    check(hp(p) == hp1 - GATOR_BITE, "barco a 3 células: o jacaré dá o bote e morde (-15)");
    ticks(GATOR_REST - 10);
    check(hp(p) == hp1 - GATOR_BITE, "depois do bote, descansa: só uma mordida");
    put_boat(p, gx + 12, gy); // o barco sai de perto
    ticks(10 * TICK_HZ);
    check(g.predators[gt].x == gx && g.predators[gt].y == gy && g.predators[gt].mode == PMODE_REST,
          "e volta devagar para o lugar dele");
    prof(p)->money = 0;
    hit_predator(&g.predators[gt], &sh);
    check(!g.predators[gt].alive && prof(p)->money == GATOR_BOUNTY_CENTS, "afundar jacaré paga $25");

    // --- orca ---
    // Com tubarão e barco por perto, ela caça o tubarão.
    clear_predators();
    put_boat(p, ox - 30, oy); // fora do faro dela (20) e do tubarão (15)
    int oc = spawn_pred(PRED_ORCA, ox, oy);
    int sk = spawn_pred(PRED_SHARK, ox + 8, oy);
    hp1 = hp(p);
    ticks(10 * TICK_HZ);
    check(!g.predators[sk].alive, "a orca caça e afunda o tubarão");
    check(hp(p) == hp1, "enquanto isso, o barco longe fica em paz");

    // Sem tubarão: barco inteiro ela deixa em paz; ferido, ela caça (passo 12).
    clear_predators();
    put_boat(p, ox, oy);
    oc = spawn_pred(PRED_ORCA, ox + 8, oy);
    hp1 = hp(p);
    ticks(5 * TICK_HZ);
    check(hp(p) == hp1 && g.predators[oc].target < 0, "barco inteiro: a orca não caça");
    prof(p)->damage = (uint16_t)(hp_max(p) / 2); // metade da vida, abaixo dos 60%
    update_stats(p);
    hp1 = hp(p);
    ticks(5 * TICK_HZ);
    check(hp(p) <= hp1 - ORCA_BITE, "barco ferido, sem tubarão: a orca vai atrás e morde");

    // Quem atira vira o alvo.
    clear_predators();
    put_boat(p, ox, oy);
    oc = spawn_pred(PRED_ORCA, ox + 25, oy); // longe demais para ela ter visto o barco
    sh.damage = 10;
    hit_predator(&g.predators[oc], &sh);
    check(g.predators[oc].target == slot, "levou tiro: a orca vai atrás de quem atirou");

    // Ferida (menos de 40%), foge e não morde mais.
    put_boat(p, ox, oy);
    g.predators[oc].x = ox + 2, g.predators[oc].y = oy;
    sh.damage = ORCA_HP * 70 / 100 - 10;
    hit_predator(&g.predators[oc], &sh);
    hp1 = hp(p);
    ticks(5 * TICK_HZ);
    check(g.predators[oc].mode == PMODE_FLEE, "ferida, a orca foge");
    check(cheb(g.predators[oc].x - p->x, g.predators[oc].y - p->y) > 10 && hp(p) == hp1, "e vai para longe sem morder");
    prof(p)->money = 0;
    sh.damage = 100;
    hit_predator(&g.predators[oc], &sh);
    check(!g.predators[oc].alive && prof(p)->money == ORCA_BOUNTY_CENTS, "afundar orca paga $60");

    printf(fails ? "\nFALHOU (%d)\n" : "\nPASSOU\n", fails);
    return fails ? 1 : 0;
}
