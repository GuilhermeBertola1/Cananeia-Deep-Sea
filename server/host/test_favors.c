// Teste do quadro de favores: inclui o game.c inteiro para poder pôr os
// barcos onde quiser e olhar o estado por dentro. Cada caso imprime OK ou
// FALHOU; no fim, "PASSOU" se todos passaram.
//
//   test_favors
#include <stdio.h>
#include "../components/game/game.c"

static int fails;
static uint8_t last_ev[MAX_PLAYERS], last_ev_species[MAX_PLAYERS];

static void on_send(int slot, const uint8_t *m, size_t len) {
    if (slot >= 0 && slot < MAX_PLAYERS && len >= 3 && m[0] == S_EVENT) last_ev[slot] = m[1], last_ev_species[slot] = m[2];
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

static void post(int slot, uint8_t kind, uint8_t a, uint8_t count, uint32_t reward) {
    uint8_t m[8] = {C_FAVOR_POST, kind, a, count, (uint8_t)reward, (uint8_t)(reward >> 8), (uint8_t)(reward >> 16),
                    (uint8_t)(reward >> 24)};
    game_receive(slot, m, 8);
}
static void take(int slot, int i) { uint8_t m[2] = {C_FAVOR_TAKE, (uint8_t)i}; game_receive(slot, m, 2); }
static void cancel(int slot, int i) { uint8_t m[2] = {C_FAVOR_CANCEL, (uint8_t)i}; game_receive(slot, m, 2); }

// Põe o barco parado em (x, y).
static void place(int slot, int x, int y) {
    player_t *p = &g.players[slot];
    p->x = x, p->y = y, p->dx = p->dy = 0, p->vel = 0;
}

// Uma célula de água fora do cais e fora da zona do porto, para escolta e socorro.
static void sea_spot(int *x, int *y) {
    for (int r = 40;; r++)
        for (int dx = -r; dx <= r; dx++)
            if (tile_is_water(tile(PORT_X + dx, PORT_Y + r)) && tile_is_water(tile(PORT_X + dx + 1, PORT_Y + r))) {
                *x = PORT_X + dx, *y = PORT_Y + r;
                return;
            }
}

static void ticks(int n) {
    for (int i = 0; i < n; i++) game_tick();
}

static int first_favor(void) {
    for (int i = 0; i < FAVOR_MAX; i++)
        if (g.favors[i].kind) return i;
    return -1;
}

int main(void) {
    game_init(1337, 42, on_send);
    int a = join_as("ana"), b = join_as("beto");
    profile_t *pa = prof(&g.players[a]), *pb = prof(&g.players[b]);
    pa->money = pb->money = 100000; // $1000 cada

    // 1. Entrega: Ana pede 5 peixes da espécie 0 por $20 no cais do porto.
    place(a, DOCK_X, DOCK_Y);
    post(a, FAVOR_DELIVERY, 0, 5, 2000);
    int f = first_favor();
    check(f >= 0 && pa->money == 98000 && pa->escrow == 2000, "pedir: a recompensa sai do dinheiro e fica em garantia");
    post(a, FAVOR_DELIVERY, 0, 5, 2000);
    check(last_ev[a] == EV_FAVOR_REFUSED && last_ev_species[a] == FAVOR_ERR_HAS_ONE, "um pedido aberto por vez");
    take(a, f);
    check(g.favors[f].state == FAVOR_OPEN, "não dá para aceitar o próprio pedido");
    take(b, f);
    check(g.favors[f].state == FAVOR_TAKEN && g.favors[f].helper == g.players[b].profile, "Beto aceita");
    pb->hold[0] = 7;
    place(b, DOCK_X + 1, DOCK_Y);
    place(a, PORT_X, PORT_Y - 3); // Ana sai do cais (os peixes vão para o porão dela)
    ticks(1);
    check(!g.favors[f].kind && pb->hold[0] == 2 && pa->hold[0] == 5, "entrega: os peixes vão para o porão de quem pediu");
    check(pb->money == 102000 && pa->escrow == 0 && pb->reputation == 1, "entrega: o ajudante recebe e ganha reputação");

    // 2. Prazo: ninguém aceita, o dinheiro volta.
    place(a, DOCK_X, DOCK_Y);
    post(a, FAVOR_DELIVERY, 1, 3, 1000);
    uint32_t before = pa->money;
    ticks(FAVOR_DELIVERY_TIME + 1);
    check(first_favor() < 0 && pa->money == before + 1000 && pa->escrow == 0, "prazo acabou sem ajudante: a garantia volta");

    // 3. Prazo com ajudante: quem aceitou e não cumpriu perde reputação.
    place(a, DOCK_X, DOCK_Y);
    post(a, FAVOR_DELIVERY, 2, 3, 1000);
    take(b, first_favor());
    place(b, PORT_X + 5, PORT_Y + 5);
    ticks(FAVOR_DELIVERY_TIME + 1);
    check(pb->reputation == 0 && pa->escrow == 0, "aceitou e deixou estourar: -1 de reputação");

    // 4. Cancelar depois de aceito: a recompensa vai para o ajudante, quem pediu perde reputação.
    place(a, DOCK_X, DOCK_Y);
    post(a, FAVOR_DELIVERY, 2, 3, 1500);
    f = first_favor();
    take(b, f);
    before = pb->money;
    cancel(a, f);
    check(!g.favors[f].kind && pb->money == before + 1500 && pa->reputation == -1, "cancelar depois de aceito");

    // 5. Desistir: o favor volta para o quadro.
    post(a, FAVOR_DELIVERY, 2, 3, 1500);
    f = first_favor();
    take(b, f);
    cancel(b, f);
    check(g.favors[f].state == FAVOR_OPEN && g.favors[f].helper == -1 && pb->reputation == -1, "o ajudante desiste");
    cancel(a, f);
    check(!g.favors[f].kind && pa->escrow == 0, "cancelar antes de aceito: a garantia volta");

    // 6. Escolta de 1 minuto no mar.
    int sx, sy;
    sea_spot(&sx, &sy);
    place(a, DOCK_X, DOCK_Y);
    post(a, FAVOR_ESCORT, 1, 0, 3000);
    f = first_favor();
    take(b, f);
    place(a, sx, sy);
    place(b, sx + 1, sy);
    ticks(60 * TICK_HZ + 2);
    check(!g.favors[f].kind && last_ev[b] == EV_FAVOR_DONE, "escolta: 1 minuto juntos no mar");

    // 7. Socorro: Ana avariada no mar, Beto para do lado por 5 s.
    pa->damage = (uint16_t)hp_max(&g.players[a]);
    update_stats(&g.players[a]);
    place(a, sx, sy);
    place(b, sx + 10, sy);
    post(a, FAVOR_RESCUE, 0, 0, 2500);
    f = first_favor();
    check(f >= 0, "socorro: só avariado e fora do cais");
    take(b, f);
    ticks(FAVOR_RESCUE_HOLD);
    check(g.favors[f].kind && hp(&g.players[a]) == 0, "socorro: longe não conta");
    place(b, sx + 1, sy);
    ticks(FAVOR_RESCUE_HOLD + 2);
    check(!g.favors[f].kind && hp(&g.players[a]) * 100 / hp_max(&g.players[a]) == FAVOR_RESCUE_HP_PCT,
          "socorro: o barco volta com metade da vida");

    // 8. Pescador NPC pega a entrega que ninguém aceitou.
    game_add_npcs(1);
    int npc = HUMAN_SLOTS;
    place(a, DOCK_X, DOCK_Y);
    post(a, FAVOR_DELIVERY, 3, 4, 1200);
    f = first_favor();
    prof(&g.players[npc])->hold[3] = 6;
    find_spawn(&g.players[npc]); // na água, perto do porto
    ticks(NPC_FAVOR_WAIT + TICK_HZ);
    check(g.favors[f].kind == 0 || g.favors[f].helper_npc == npc, "NPC aceita depois de 2 min");
    int i;
    for (i = 0; i < 3 * 60 * TICK_HZ && g.favors[f].kind; i++) game_tick();
    check(!g.favors[f].kind && pa->escrow == 0 && pa->hold[3] == 4, "NPC leva os peixes até o balcão");

    // 9. Servidor reiniciou com dinheiro em garantia: volta para o perfil.
    pa->escrow = 777;
    before = pa->money;
    favors_refund_all_at_boot();
    check(pa->money == before + 777 && pa->escrow == 0, "reiniciar devolve a garantia");

    // 10. Perfil da v1.2 (336 bytes): os campos novos começam zerados.
    profile_t old;
    memset(&old, 0xAB, sizeof old);
    profile_upgrade(&old, 336);
    check(old.reputation == 0 && old.favors_done == 0 && old.escrow == 0 && old.waypoint[7][1] == 0xABAB,
          "perfil antigo: reputação e garantia zeradas, o resto igual");

    printf("\n%s\n", fails ? "NÃO PASSOU" : "PASSOU");
    return fails ? 1 : 0;
}
