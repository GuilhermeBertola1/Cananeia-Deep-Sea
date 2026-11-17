// Teste da procura adaptativa dos balcões (passo 5 da v1.3): inclui o game.c
// inteiro para mexer nos balcões por dentro. Cada caso imprime OK ou FALHOU;
// no fim, "PASSOU" se todos passaram.
//
//   test_market
#include <stdio.h>
#include "../components/game/game.c"

static int fails;

static void on_send(int slot, const uint8_t *m, size_t len) { (void)slot, (void)m, (void)len; }

static void check(int ok, const char *what) {
    printf("%s %s\n", ok ? "OK     " : "FALHOU ", what);
    if (!ok) fails++;
}

// Zera o que os balcões receberam e põe a procura de todos na inicial.
static void reset_markets(void) {
    for (int id = 0; id < market_count(); id++) {
        market_t *m = market_get(id);
        for (int sp = 0; sp < FISH_COUNT; sp++) m->recent[sp] = 0, m->demand[sp] = m->base[sp];
    }
}

int main(void) {
    game_init(1337, 42, on_send);
    // demand_step: fatia daqui contra a fatia do mar.
    check(demand_step(0, 0, 0, 0) == 0, "ninguém vendeu nada: não muda");
    check(demand_step(0, 100, 0, 1000) == DEMAND_ADAPT_SMALL, "ninguém traz a espécie: sobe um pouco");
    check(demand_step(5, 10, 100, 1000) == 0, "poucos peixes no balcão: não tira conclusão");
    check(demand_step(50, 100, 100, 1000) == -DEMAND_ADAPT_BIG, "recebeu 5x a sua parte: cai muito");
    check(demand_step(13, 100, 100, 1000) == -DEMAND_ADAPT_SMALL, "recebeu 30% a mais: cai pouco");
    check(demand_step(10, 100, 100, 1000) == 0, "recebeu a sua parte: não muda");
    check(demand_step(7, 100, 100, 1000) == DEMAND_ADAPT_SMALL, "recebeu 30% a menos: sobe pouco");
    check(demand_step(2, 100, 100, 1000) == DEMAND_ADAPT_BIG, "recebeu 1/5 da sua parte: sobe muito");

    // Precisa de pelo menos uma vila para ter dois balcões.
    for (int i = 0; i < 400 && g.village_count == 0; i++) struct_resolve_near(PORT_X + i * 37, PORT_Y + (i % 7) * 41);
    check(g.village_count > 0, "achou uma vila para o teste");
    if (g.village_count == 0) return 1;
    market_t *port = &g.port_market, *vil = &g.villages[0].market;

    // O porto recebe só sardinha e a vila só atum: a sardinha cai no porto e
    // sobe na vila, o atum o contrário.
    reset_markets();
    market_sold(port, FISH_SARDINHA, 200);
    market_sold(vil, FISH_ATUM, 200);
    int ps = port->demand[FISH_SARDINHA], pt = port->demand[FISH_ATUM];
    int vs = vil->demand[FISH_SARDINHA], vt = vil->demand[FISH_ATUM];
    market_adapt();
    check(port->demand[FISH_SARDINHA] < ps, "porto lotado de sardinha: procura de sardinha cai");
    check(port->demand[FISH_ATUM] > pt, "porto sem atum: procura de atum sobe");
    check(vil->demand[FISH_SARDINHA] > vs, "vila sem sardinha: procura de sardinha sobe");
    check(vil->demand[FISH_ATUM] < vt, "vila lotada de atum: procura de atum cai");
    check(port->recent[FISH_SARDINHA] == 0 && vil->recent[FISH_ATUM] == 0, "a janela recomeça do zero");

    // Repetindo muitas vezes, a procura vai longe mas fica nos limites. Os dois
    // balcões são vizinhos, então a difusão puxa um para o outro: o porto não
    // chega no mínimo, mas fica bem abaixo da vila.
    for (int i = 0; i < 100; i++) {
        market_sold(port, FISH_SARDINHA, 200);
        market_sold(vil, FISH_ATUM, 200);
        market_adapt();
    }
    check(port->demand[FISH_SARDINHA] < port->base[FISH_SARDINHA], "porto sempre lotado de sardinha: fica abaixo da inicial");
    check(vil->demand[FISH_SARDINHA] >= vil->base[FISH_SARDINHA] + 15, "vila sempre sem sardinha: fica bem acima da inicial");
    int inside = 1;
    for (int id = 0; id < market_count(); id++)
        for (int sp = 0; sp < FISH_COUNT; sp++) {
            int d = market_get(id)->demand[sp];
            if (d < DEMAND_MIN || d > DEMAND_MAX) inside = 0;
        }
    check(inside, "toda procura fica entre 70% e 150%");

    // Difusão: dois vizinhos com gostos diferentes se aproximam, e o que um
    // perde o outro ganha (a soma dos desvios não muda).
    reset_markets();
    port->demand[FISH_POLVO] = (uint8_t)(port->base[FISH_POLVO] + 20);
    int sum_before = 0, sum_after = 0;
    for (int id = 0; id < market_count(); id++) sum_before += market_get(id)->demand[FISH_POLVO] - market_get(id)->base[FISH_POLVO];
    market_diffuse_demand();
    for (int id = 0; id < market_count(); id++) sum_after += market_get(id)->demand[FISH_POLVO] - market_get(id)->base[FISH_POLVO];
    check(port->demand[FISH_POLVO] < port->base[FISH_POLVO] + 20, "difusão: o porto perde um pouco do gosto por polvo");
    check(vil->demand[FISH_POLVO] > vil->base[FISH_POLVO], "difusão: a vila vizinha ganha um pouco");
    check(sum_before == sum_after, "difusão: a soma dos gostos não muda");

    // Sem venda nenhuma, volta para a inicial (1% por troca, mais o sorteio de +-1%).
    for (int i = 0; i < 100; i++) market_adapt();
    int far = 0;
    for (int id = 0; id < market_count(); id++)
        for (int sp = 0; sp < FISH_COUNT; sp++) {
            int d = market_get(id)->demand[sp] - market_get(id)->base[sp];
            if (d > 2 || d < -2) far++;
        }
    check(far == 0, "sem vendas, toda procura volta para perto da inicial");

    printf(fails ? "\nFALHOU (%d)\n" : "\nPASSOU\n", fails);
    return fails ? 1 : 0;
}
