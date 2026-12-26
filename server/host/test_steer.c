// Teste do movimento contínuo (passo 7b da v1.3): inclui o game.c inteiro para
// pôr o barco onde quiser e olhar a posição, a proa e a velocidade por dentro.
// Cada caso imprime OK ou FALHOU; no fim, "PASSOU" se todos passaram.
//
//   test_steer
#include <stdio.h>
#include "../components/game/game.c"

static int fails;

static void on_send(int slot, const uint8_t *m, size_t len) { (void)slot, (void)m, (void)len; }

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

static void send2(int slot, uint8_t op, int a, int b) {
    uint8_t m[3] = {op, (uint8_t)(int8_t)a, (uint8_t)(int8_t)b};
    game_receive(slot, m, 3);
}

static void ticks(int n) {
    for (int i = 0; i < n; i++) game_tick();
}

// Um quadrado de (2r+1)² células de água funda, fora das zonas seguras, em
// quadrados cada vez maiores em volta do porto.
static int find_open_water(int r, int *ox, int *oy) {
    for (int d = 60; d < 3000; d += 11)
        for (int k = -d; k <= d; k += 13)
            for (int side = 0; side < 4; side++) {
                int x = PORT_X + (side == 0 ? -d : side == 1 ? d : k), y = PORT_Y + (side == 2 ? -d : side == 3 ? d : k);
                int ok = 1;
                for (int dy = -r; dy <= r && ok; dy++)
                    for (int dx = -r; dx <= r && ok; dx++) ok = tile(x + dx, y + dy) == TILE_DEEP && !in_safe_zone(x + dx, y + dy);
                if (ok) return *ox = x, *oy = y, 1;
            }
    return 0;
}

// Põe o barco parado no meio da célula (x, y), apontando para `angle`.
static void put_boat(player_t *p, int x, int y, uint16_t angle) {
    p->x = x, p->y = y, p->px = x * 256 + 128, p->py = y * 256 + 128;
    p->angle = angle, p->speed_q = 0, p->vel = 0, p->dx = p->dy = 0, p->blocked = 0;
    prof(p)->damage = 0;
    update_stats(p);
}

static int64_t dist2_q(const player_t *p, int32_t x0, int32_t y0) {
    int64_t dx = p->px - x0, dy = p->py - y0;
    return dx * dx + dy * dy;
}

static int isqrt64(int64_t v) {
    int64_t r = 0;
    while ((r + 1) * (r + 1) <= v) r++; // devagar, mas só roda 2 vezes
    return (int)r;
}

int main(void) {
    game_init(1337, 42, on_send);
    int slot = join_as("robo1");
    player_t *p = &g.players[slot];
    g.next_boss = 999999, g.next_event = 999999, g.next_shark = 999999; // nada atrapalha
    for (int i = 0; i < MAX_PREDATORS; i++) g.predators[i].alive = 0;
    int ox = 0, oy = 0;
    check(find_open_water(30, &ox, &oy), "achou mar aberto em volta para o teste");

    // --- a tabela de seno ---
    check(sin_q14(0) == 0 && sin_q14(16384) == 16384 && sin_q14(32768) == 0 && sin_q14(49152) == -16384,
          "seno de 0°, 90°, 180° e 270°");
    int worst = 0;
    for (int a = 0; a < 65536; a += 97) {
        int s = sin_q14((uint16_t)a), c = cos_q14((uint16_t)a);
        int64_t r2 = (int64_t)s * s + (int64_t)c * c, one = 16384LL * 16384;
        int err = (int)((r2 > one ? r2 - one : one - r2) * 10000 / one);
        if (err > worst) worst = err;
        int neg = sin_q14((uint16_t)-a) + s;
        if (neg < -1 || neg > 1) worst = 9999; // arredonda para baixo: pode errar 1
    }
    check(worst <= 10, "sen² + cos² = 1 (erro até 0,1%) e sen(-a) = -sen(a) (com erro de 1)");

    // --- posição contínua ---
    p->x = ox, p->y = oy, p->px = p->py = 0;
    ticks(1);
    check(p->px == ox * 256 + 128 && p->py == oy * 256 + 128, "barco posto noutra célula vai para o meio dela");

    put_boat(p, ox - 20, oy, 0);
    send2(slot, C_INPUT, 1, 0); // leste
    int fracs = 0, last_frac = -1;
    for (int t = 0; t < 30; t++) {
        game_tick();
        if ((p->px & 255) != last_frac) fracs++, last_frac = p->px & 255;
    }
    check(p->x > ox - 20 + 5, "segurando para o leste, o barco anda");
    check(fracs >= 10, "a posição muda dentro da célula, não só de célula em célula");
    check(p->vel == p->speed, "chega na velocidade máxima");
    check(p->py == oy * 256 + 128, "indo reto para o leste, não sai da linha");

    // Na diagonal anda o mesmo tanto que reto (antes andava 41% a mais).
    put_boat(p, ox - 20, oy, 0);
    send2(slot, C_INPUT, 1, 0);
    ticks(25);
    int64_t straight = dist2_q(p, (ox - 20) * 256 + 128, oy * 256 + 128);
    put_boat(p, ox - 15, oy - 15, 0);
    send2(slot, C_INPUT, 1, 1);
    ticks(25);
    int64_t diag = dist2_q(p, (ox - 15) * 256 + 128, (oy - 15) * 256 + 128);
    printf("        em 2,5 s: reto %d células, diagonal %d\n", isqrt64(straight) / 256, isqrt64(diag) / 256);
    check(diag * 100 > straight * 96 && diag * 100 < straight * 104, "na diagonal anda o mesmo que reto");

    // --- leme ---
    put_boat(p, ox, oy, 0);
    send2(slot, C_INPUT, 0, 1); // parado, manda para o sul
    ticks(1);
    check(p->angle == 16384, "parado, a proa vira na hora");
    put_boat(p, ox - 20, oy, 0);
    send2(slot, C_INPUT, 1, 0);
    ticks(20); // embalado para o leste
    send2(slot, C_INPUT, 0, 1); // agora para o sul
    int rate = turn_rate(p), max_step = 0, prev = p->angle;
    for (int t = 0; t < 40; t++) {
        game_tick();
        int step = (int16_t)(uint16_t)(p->angle - prev);
        if (step > max_step) max_step = step;
        prev = p->angle;
    }
    check(max_step > 0 && max_step <= rate, "andando, a proa vira aos pouquinhos (no máximo o do leme por tick)");
    check(p->angle == 16384, "e termina apontando para o sul");

    // --- C_STEER: acelerador e leme direto ---
    put_boat(p, ox, oy, 0);
    send2(slot, C_STEER, 127, 0);
    ticks(20);
    check(p->steer_mode == 1 && p->vel == p->speed && p->angle == 0, "C_STEER com acelerador todo: acelera reto");
    uint16_t a0 = p->angle;
    send2(slot, C_STEER, 127, 127);
    ticks(1);
    check((uint16_t)(p->angle - a0) == (uint16_t)rate, "leme todo para a direita: gira o do leme por tick");
    a0 = p->angle;
    send2(slot, C_STEER, 127, -64);
    ticks(1);
    check((int16_t)(uint16_t)(p->angle - a0) == -64 * rate / 127, "meio leme para a esquerda: gira metade, para o outro lado");

    // Freio: acelerador para trás para mais rápido que só soltar.
    put_boat(p, ox - 20, oy, 0);
    send2(slot, C_STEER, 127, 0);
    ticks(20);
    send2(slot, C_STEER, 0, 0);
    int coast = 0;
    while (p->speed_q && coast < 100) game_tick(), coast++;
    put_boat(p, ox - 20, oy, 0);
    send2(slot, C_STEER, 127, 0);
    ticks(20);
    send2(slot, C_STEER, -127, 0);
    int brake = 0;
    while (p->speed_q && brake < 100) game_tick(), brake++;
    printf("        para em %d ticks soltando e em %d freando\n", coast, brake);
    check(brake * 2 <= coast + 1, "freando para na metade do tempo");
    send2(slot, C_INPUT, 0, 0);
    check(p->steer_mode == 0, "um C_INPUT volta para o teclado");

    // --- costa ---
    // Uma célula de água com terra a leste e a nordeste e água ao norte: indo
    // para o nordeste, o barco desliza para o norte em vez de bater.
    int sx = -1, sy = -1;
    for (int y = PORT_Y - 300; y < PORT_Y + 300 && sx < 0; y++)
        for (int x = PORT_X - 300; x < PORT_X + 300 && sx < 0; x++) {
            if (in_safe_zone(x, y) || !tile_is_sailable(tile(x, y))) continue;
            if (tile_is_sailable(tile(x + 1, y)) || tile_is_sailable(tile(x + 1, y - 1))) continue;
            int ok = 1;
            for (int k = 1; k <= 4 && ok; k++) ok = tile_is_sailable(tile(x, y - k)) && !tile_is_sailable(tile(x + 1, y - k));
            if (ok) sx = x, sy = y;
        }
    check(sx >= 0, "achou uma costa reta para o teste");
    put_boat(p, sx, sy, (uint16_t)(65536 - ANGLE_45)); // nordeste
    p->px = sx * 256 + 250; // colado na costa
    p->speed_q = 3 * SPEED_Q;
    send2(slot, C_STEER, 127, 0);
    int hp0 = hp(p);
    ticks(8);
    check(p->y < sy && p->x == sx, "batendo de lado na costa, desliza por ela");
    check(hp(p) == hp0, "e não se machuca");

    put_boat(p, sx, sy, 0); // leste: de frente para a terra, a toda
    p->speed_q = (uint16_t)(p->speed * SPEED_Q);
    hp0 = hp(p);
    ticks(1);
    check(p->speed_q == 0 && p->x == sx && hp(p) < hp0, "de frente para a terra a toda: bate, para e se machuca");
    send2(slot, C_STEER, 127, 0);
    ticks(20);
    check(p->x == sx && tile_is_sailable(tile(p->x, p->y)), "insistindo, encosta na costa mas não entra na terra");
    send2(slot, C_INPUT, 0, 0);

    // --- mesma semente, mesmo caminho ---
    int32_t end[2][2];
    for (int run = 0; run < 2; run++) {
        put_boat(p, ox, oy, 0);
        for (int t = 0; t < 300; t++) {
            send2(slot, C_STEER, 100, (t / 30) % 2 ? 90 : -70);
            game_tick();
        }
        end[run][0] = p->px, end[run][1] = p->py;
    }
    check(end[0][0] == end[1][0] && end[0][1] == end[1][1], "o mesmo comando dá exatamente o mesmo caminho");

    printf(fails ? "\nFALHOU (%d)\n" : "\nPASSOU\n", fails);
    return fails ? 1 : 0;
}
