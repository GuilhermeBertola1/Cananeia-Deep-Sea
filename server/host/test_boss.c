// Teste dos bosses adaptativos (passo 6 da v1.3): inclui o game.c inteiro para
// pôr robôs em volta do boss e olhar o cérebro dele por dentro.
//
// Para cada boss, dois jeitos de lutar, cada um com um cérebro novo:
//   longe: 4 robôs a 14 células, atirando de mosquete;
//   perto: 4 robôs colados nele (3 células), atirando de arpão.
// Cada um luta várias vezes seguidas (o boss lembra de uma luta para a outra).
// No fim mostra quantas vezes ele usou cada golpe e a nota de cada um, e
// confere que ele aprendeu golpes diferentes contra cada jeito.
//
//   test_boss [lutas]     (padrão: 8 lutas por jeito)
#include <stdio.h>
#include <stdlib.h>
#include "../components/game/game.c"

#define ROBOTS 4
#define ROBOT_DAMAGE 8       // por tiro
#define ROBOT_RELOAD 10      // ticks entre tiros
#define FAR_DIST 14          // mosquete: alcance 14
#define NEAR_DIST 3

static int fails;
static int robots[ROBOTS];
static int deaths;

static void on_send(int slot, const uint8_t *m, size_t len) {
    if (slot >= 0 && slot < MAX_PLAYERS && len >= 3 && m[0] == S_EVENT && m[1] == EV_DIED) deaths++;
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

// Põe o robô i a `dist` células do boss, no ângulo dele (água navegável perto dali).
static void robot_place(int i, int dist) {
    player_t *p = &g.players[robots[i]];
    int tx = g.boss.x + DIR16_X[i * 4] * dist / 8, ty = g.boss.y + DIR16_Y[i * 4] * dist / 8;
    for (int r = 0; r < 6; r++)
        for (int dy = -r; dy <= r; dy++)
            for (int dx = -r; dx <= r; dx++)
                if (tile_is_sailable(tile(tx + dx, ty + dy)) && !in_safe_zone(tx + dx, ty + dy)) {
                    p->x = tx + dx, p->y = ty + dy, p->vel = 0, p->dx = p->dy = 0;
                    return;
                }
}

// Um tick dos robôs: voltam para a distância deles (devagar) e atiram no boss.
static void robots_tick(int dist, uint32_t t) {
    for (int i = 0; i < ROBOTS; i++) {
        player_t *p = &g.players[robots[i]];
        if (p->state != SLOT_PLAYING) continue;
        int d = cheb(p->x - g.boss.x, p->y - g.boss.y);
        if (d > 40) { robot_place(i, dist); continue; } // afundou e voltou do porto
        if (!p->grabbed && t % 2 == 0 && (d > dist + 1 || d < dist - 1)) {
            int s = d > dist ? 1 : -1; // anda na direção do boss, ou foge dele
            int nx = p->x + s * ((g.boss.x > p->x) - (g.boss.x < p->x));
            int ny = p->y + s * ((g.boss.y > p->y) - (g.boss.y < p->y));
            if (tile_is_sailable(tile(nx, ny))) p->x = nx, p->y = ny;
        }
        if ((t + (uint32_t)i * 3) % ROBOT_RELOAD == 0 && d <= FAR_DIST && hp(p) > 0) {
            shot_t sh = {.alive = 1, .owner = (uint8_t)robots[i], .damage = ROBOT_DAMAGE, .fx = FX_NONE};
            hit_boss(&sh, g.boss.x, g.boss.y);
        }
    }
}

typedef struct {
    int fights, killed, deaths;
    uint32_t ticks;
} result_t;

// Várias lutas seguidas contra o boss `kind`, com os robôs a `dist` células.
static result_t fight(uint8_t kind, int dist, int fights) {
    result_t res = {0};
    brain_init(&g.boss_brain[kind], BOSS_MOVES[kind].count, 7 + kind);
    deaths = 0;
    for (int f = 0; f < fights; f++) {
        g.boss = (boss_t){0};
        start_boss(kind);
        if (!g.boss.kind) { printf("não achou lugar para o boss\n"); return res; }
        for (int i = 0; i < ROBOTS; i++) {
            player_t *p = &g.players[robots[i]];
            prof(p)->damage = 0;
            update_stats(p);
            robot_place(i, dist);
        }
        uint32_t t = 0;
        while (g.boss.kind == kind && t < BOSS_TIME) {
            robots_tick(dist, t++);
            game_tick();
            for (int i = 0; i < ROBOTS; i++) { // avariado: volta para a luta (queremos ver o boss, não a viagem)
                player_t *p = &g.players[robots[i]];
                if (hp(p) == 0) robot_place(i, dist);
            }
        }
        res.fights++;
        res.killed += !g.boss.kind;
        res.ticks += t;
        g.boss = (boss_t){0};
        g.next_boss = g.tick + 999999; // a agenda normal não atrapalha
    }
    res.deaths = deaths;
    return res;
}

static const char *MOVE_NAME[] = {"-",     "investida", "mergulho", "frenesi", "tentáculos", "dash",
                                  "tinta", "redemoinho", "anel",    "chamado", "olhar"};

static void report(uint8_t kind, const char *style, result_t r) {
    const brain_t *br = &g.boss_brain[kind];
    printf("  %-5s %d lutas, %d afundado(s), %.0f s em média, %d robôs afundados | ", style, r.fights, r.killed,
           r.fights ? r.ticks / (double)r.fights / TICK_HZ : 0.0, r.deaths);
    for (int i = 0; i < BOSS_MOVES[kind].count; i++)
        printf("%s %ux nota %d  ", MOVE_NAME[BOSS_MOVES[kind].m[i].move], br->tries[i], br->value[i]);
    printf("-> prefere %s\n", MOVE_NAME[BOSS_MOVES[kind].m[brain_best(br)].move]);
}

// Entre os golpes da fase 1, o de maior nota.
static int best_phase1(uint8_t kind) {
    const brain_t *br = &g.boss_brain[kind];
    int best = 0;
    for (int i = 1; i < BOSS_MOVES[kind].count - 1; i++)
        if (br->value[i] > br->value[best]) best = i;
    return BOSS_MOVES[kind].m[best].move;
}

int main(int argc, char **argv) {
    int fights = argc > 1 ? atoi(argv[1]) : 8;
    game_init(1337, 42, on_send);
    for (int i = 0; i < ROBOTS; i++) {
        char name[16];
        snprintf(name, sizeof name, "robo%d", i + 1);
        robots[i] = join_as(name);
    }
    g.next_boss = 999999;

    const char *names[] = {"", "Megalodon", "Kraken", "Cthulhu"};
    int prefer[BOSS_COUNT][2];
    for (uint8_t kind = 1; kind < BOSS_COUNT; kind++) {
        printf("%s\n", names[kind]);
        result_t far = fight(kind, FAR_DIST, fights);
        report(kind, "longe", far);
        prefer[kind][0] = best_phase1(kind);
        result_t near = fight(kind, NEAR_DIST, fights);
        report(kind, "perto", near);
        prefer[kind][1] = best_phase1(kind);
        check(far.fights == fights && near.fights == fights, "as lutas aconteceram");
        check(far.deaths + near.deaths > 0, "o boss afunda alguém");
    }
    check(prefer[BOSS_KRAKEN][0] != BMOVE_GRAB, "Kraken contra quem fica longe: não fica nos tentáculos (não alcançam)");
    check(prefer[BOSS_KRAKEN][1] != prefer[BOSS_KRAKEN][0], "Kraken: golpe preferido muda com o jeito de lutar");

    printf(fails ? "\nFALHOU (%d)\n" : "\nPASSOU\n", fails);
    return fails ? 1 : 0;
}
