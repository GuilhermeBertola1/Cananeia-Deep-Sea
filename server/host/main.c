// Servidor de teste para o PC: o mesmo núcleo do ESP32 (components/game),
// com um servidor HTTP + WebSocket mínimo no lugar do esp_http_server.
// Serve o cliente web compilado e o jogo em ws://localhost:8080/ws. Também:
//   /status  saúde do servidor em JSON (os mesmos nomes do ESP32);
//   /agentes o que os pescadores NPC, os piratas e os bosses estão pensando, em JSON;
//   /painel  uma página que mostra o /agentes e se atualiza sozinha.
//
// Uso: cananeia-host [pasta-do-cliente] [porta] [NPCs do porto] [NPCs por vila]
//   cananeia-host client\build\web 8080       -> 6 no porto e 6 em cada vila perto de alguém
//   cananeia-host client\build\web 8080 6 0   -> só os 6 do porto
//   cananeia-host client\build\web 8080 0 0   -> sem NPC
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include "game.h"
#include "world.h"

#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
typedef SOCKET sock_t;
#define close_sock closesocket
#define BAD_SOCK INVALID_SOCKET
static uint64_t now_us(void) {
    static LARGE_INTEGER freq;
    LARGE_INTEGER t;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t);
    return (uint64_t)(t.QuadPart / freq.QuadPart * 1000000 + t.QuadPart % freq.QuadPart * 1000000 / freq.QuadPart);
}
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int sock_t;
#define close_sock close
#define BAD_SOCK (-1)
static uint64_t now_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000 + (uint64_t)ts.tv_nsec / 1000;
}
#endif
static uint64_t now_ms(void) { return now_us() / 1000; }

#define MAX_CLIENTS 16
#define IN_CAP 8192

typedef struct {
    sock_t fd;
    int is_ws;
    int slot; // slot do jogo, -1 se não tem
    uint8_t in[IN_CAP];
    size_t in_len;
} client_t;

static client_t clients[MAX_CLIENTS];
static int slot_client[MAX_PLAYERS];
static const char *www = "../client/build/web";

// Saúde do servidor (rota /status), com os mesmos nomes do ESP32.
static struct {
    uint64_t started_ms;
    uint64_t tick_sum_us, ticks; // para a média
    uint64_t tick_max_us;
    unsigned late_ticks, joins;
} stats;

// --- SHA-1 e base64, só para o aperto de mão do WebSocket --------------------

static uint32_t rol(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }

static void sha1(const uint8_t *data, size_t len, uint8_t out[20]) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    size_t total = ((len + 8) / 64 + 1) * 64;
    uint8_t *msg = calloc(total, 1);
    memcpy(msg, data, len);
    msg[len] = 0x80;
    uint64_t bits = (uint64_t)len * 8;
    for (int i = 0; i < 8; i++) msg[total - 1 - i] = (uint8_t)(bits >> (8 * i));
    for (size_t off = 0; off < total; off += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++)
            w[i] = (uint32_t)msg[off + 4 * i] << 24 | msg[off + 4 * i + 1] << 16 | msg[off + 4 * i + 2] << 8 |
                   msg[off + 4 * i + 3];
        for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) f = (b & c) | (~b & d), k = 0x5A827999;
            else if (i < 40) f = b ^ c ^ d, k = 0x6ED9EBA1;
            else if (i < 60) f = (b & c) | (b & d) | (c & d), k = 0x8F1BBCDC;
            else f = b ^ c ^ d, k = 0xCA62C1D6;
            uint32_t t = rol(a, 5) + f + e + k + w[i];
            e = d, d = c, c = rol(b, 30), b = a, a = t;
        }
        h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e;
    }
    free(msg);
    for (int i = 0; i < 20; i++) out[i] = (uint8_t)(h[i / 4] >> (24 - 8 * (i % 4)));
}

static void base64(const uint8_t *in, size_t len, char *out) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = in[i] << 16 | (i + 1 < len ? in[i + 1] << 8 : 0) | (i + 2 < len ? in[i + 2] : 0);
        out[o++] = T[v >> 18 & 63];
        out[o++] = T[v >> 12 & 63];
        out[o++] = i + 1 < len ? T[v >> 6 & 63] : '=';
        out[o++] = i + 2 < len ? T[v & 63] : '=';
    }
    out[o] = 0;
}

// --- envio ------------------------------------------------------------------

static void send_raw(sock_t fd, const void *data, size_t len) {
    const char *p = data;
    while (len > 0) {
        int n = send(fd, p, (int)len, 0);
        if (n <= 0) return;
        p += n;
        len -= (size_t)n;
    }
}

static void ws_send(sock_t fd, uint8_t opcode, const uint8_t *data, size_t len) {
    uint8_t head[4] = {0x80 | opcode};
    size_t head_len = 2;
    if (len < 126) {
        head[1] = (uint8_t)len;
    } else {
        head[1] = 126;
        head[2] = (uint8_t)(len >> 8);
        head[3] = (uint8_t)len;
        head_len = 4;
    }
    send_raw(fd, head, head_len);
    send_raw(fd, data, len);
}

static void game_send(int slot, const uint8_t *data, size_t len) {
    int c = slot_client[slot];
    if (c >= 0) ws_send(clients[c].fd, 0x2, data, len);
}

// --- HTTP -------------------------------------------------------------------

static const char *content_type(const char *path) {
    const char *dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";
    if (!strcmp(dot, ".html")) return "text/html; charset=utf-8";
    if (!strcmp(dot, ".js")) return "text/javascript";
    if (!strcmp(dot, ".wasm")) return "application/wasm";
    if (!strcmp(dot, ".css")) return "text/css";
    return "application/octet-stream";
}

static void http_reply(sock_t fd, const char *status, const char *type, const void *body, size_t len) {
    char head[256];
    int n = snprintf(head, sizeof head,
                     "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-cache\r\n"
                     "Connection: close\r\n\r\n",
                     status, type, len);
    send_raw(fd, head, (size_t)n);
    send_raw(fd, body, len);
}

static void serve_status(sock_t fd) {
    char body[384];
    game_stats_t gs;
    game_stats(&gs);
    int n = snprintf(body, sizeof body,
                     "{\"version\":\"pc\",\"uptime_s\":%llu,\"players\":%d,\"joins\":%u"
                     ",\"tick_avg_us\":%llu,\"tick_max_us\":%llu,\"late_ticks\":%u,\"chunks\":%zu"
                     ",\"npcs\":%d,\"npcs_vila\":%d,\"npcs_foram_embora\":%u}",
                     (unsigned long long)((now_ms() - stats.started_ms) / 1000), game_online(), stats.joins,
                     (unsigned long long)(stats.ticks ? stats.tick_sum_us / stats.ticks : 0),
                     (unsigned long long)stats.tick_max_us, stats.late_ticks, game_chunks(), gs.npcs, gs.npcs_village,
                     gs.npc_left);
    http_reply(fd, "200 OK", "application/json", body, (size_t)n);
}

// O que cada agente está pensando (game_agents_json). 64 KB cabem os 64 NPCs com folga.
static void serve_agents(sock_t fd) {
    static char body[64 * 1024];
    size_t n = game_agents_json(body, sizeof body);
    http_reply(fd, "200 OK", "application/json", body, n);
}

// O painel: uma página só, sem arquivo à parte, que busca o /agentes a cada 2 s
// e desenha uma tabela por cérebro. A barra de cada braço é a média dele
// comparada com a maior; o braço de agora fica marcado com ▶ e o melhor em negrito.
static const char PAINEL_HTML[] =
    "<!doctype html><html lang='pt-BR'><head><meta charset='utf-8'><title>Cananeia: agentes</title>"
    "<meta name='viewport' content='width=device-width, initial-scale=1'>"
    "<style>"
    "body{background:#0b1622;color:#d8e2ec;font:14px/1.4 monospace;margin:16px}"
    "h1{font-size:18px;margin:0 0 4px}h2{font-size:15px;margin:22px 0 6px;color:#ffd166}"
    "table{border-collapse:collapse;margin-bottom:8px}"
    "td,th{padding:2px 10px 2px 0;text-align:left;vertical-align:top;white-space:nowrap}"
    "th{color:#8aa0b4;font-weight:normal}.best{font-weight:bold;color:#fff}.dim{color:#8aa0b4}"
    ".bar{display:inline-block;height:9px;background:#4ecdc4;margin-right:6px}.neg{background:#ff6b6b}"
    ".card{display:inline-block;border:1px solid #23384c;padding:8px 12px;margin:0 10px 10px 0;vertical-align:top}"
    "</style></head><body>"
    "<h1>O que os agentes estão pensando</h1>"
    "<div class='dim' id='info'>carregando...</div>"
    "<h2>Bosses</h2><div id='bosses'></div>"
    "<h2>Piratas</h2><div id='piratas'></div>"
    "<h2>Pescadores NPC</h2><div id='npcs'></div>"
    "<script>"
    // Uma tabela de braços: nome, barra da média, média, vezes.
    "function arms(names,b,unit){"
    " var max=Math.max.apply(null,b.medias.map(Math.abs).concat([0.01]));"
    " var h='<table><tr><th></th><th>média ('+unit+')</th><th></th><th>vezes</th></tr>';"
    " names.forEach(function(n,i){var v=b.medias[i],w=Math.round(Math.abs(v)/max*120);"
    "  h+='<tr'+(i==b.melhor?\" class='best'\":'')+'><td>'+(i==b.atual?'▶ ':'  ')+n+'</td>'"
    "   +\"<td><span class='bar\"+(v<0?' neg':'')+\"' style='width:\"+w+\"px'></span></td>\""
    "   +'<td>'+v.toFixed(2)+'</td><td>'+b.vezes[i]+'</td></tr>';});"
    " return h+'</table><div class=dim>explora '+Math.round(b.epsilon*100)+'% das vezes</div>';}"
    "function esc(s){return String(s).replace(/[&<>]/g,function(c){return {'&':'&amp;','<':'&lt;','>':'&gt;'}[c];});}"
    "function draw(a){"
    " document.getElementById('info').textContent='tick '+a.tick+' ('+Math.floor(a.tick/600)+' min de servidor), atualiza a cada 2 s';"
    " var h='';a.bosses.forEach(function(b){var now=a.boss_agora&&a.boss_agora.nome==b.nome;"
    "  b.atual=now?b.golpes.indexOf(a.boss_agora.golpe):-1;"
    "  var g=now&&a.boss_agora.golpe?a.boss_agora.golpe+' ('+a.boss_agora.etapa+'), ':'';"
    "  h+=\"<div class='card'><b>\"+b.nome+'</b>'+(now?' <span class=dim>no mar: '+g"
    "   +'fase '+a.boss_agora.fase+', '+a.boss_agora.vida+'% de vida</span>':'')+arms(b.golpes,b,'pontos')+'</div>';});"
    " document.getElementById('bosses').innerHTML=h;"
    " var p=a.piratas;p.atual=-1;"
    " h=\"<div class='card'><b>Irmandade</b> <span class=dim>\"+p.cacadas+' caçadas, afundaram '+p.afundaram+', afundados '+p.afundados+'</span>'"
    "  +arms(p.jeitos,p,'R$ por caçada')+'</div>';"
    " if(p.no_mar.length){h+=\"<table><tr><th>pirata</th><th>fazendo</th><th>atrás de</th><th>presa</th><th>porão</th><th>vida</th></tr>\";"
    "  p.no_mar.forEach(function(q){var hunt=q.fase=='caçando'||q.fase=='saqueando';"
    "   h+='<tr><td>'+esc(q.nome)+'</td><td>'+q.fase+'</td><td>'+(hunt?p.jeitos[q.jeito]:'-')+'</td><td>'"
    "   +(q.presa?esc(q.presa):'-')+'</td><td>'+q.porao+'</td><td>'+q.vida+'%</td></tr>';});h+='</table>';}"
    " else h+='<div class=dim>nenhum pirata no mar agora</div>';"
    " document.getElementById('piratas').innerHTML=h;"
    // NPCs: uma linha por NPC (são muitos). Nas médias, ▶ é a estratégia da
    // viagem de agora e o negrito a melhor; embaixo, quantos acham cada uma a melhor.
    " if(!a.npcs.length){document.getElementById('npcs').innerHTML='<div class=dim>nenhum pescador NPC no mar</div>';return;}"
    " var votes=a.estrategias.map(function(){return 0;});"
    " h='<table><tr><th>#</th><th>nome</th><th>mora no</th><th>fazendo</th>';"
    " a.estrategias.forEach(function(e){h+='<th>'+e+'</th>';});"
    " h+='<th>dinheiro</th><th>vida</th><th>explora</th></tr>';"
    " a.npcs.forEach(function(n){votes[n.melhor]++;"
    "  h+='<tr><td class=dim>'+n.id+'</td><td>'+esc(n.nome)+'</td><td>'+n.casa+'</td><td>'+n.fase+(n.explorou?' (testando)':'')+'</td>';"
    "  n.medias.forEach(function(v,i){h+='<td'+(i==n.melhor?\" class='best'\":'')+'>'+(i==n.estrategia?'▶ ':'')+v.toFixed(0)"
    "   +' <span class=dim>×'+n.vezes[i]+'</span></td>';});"
    "  h+='<td>$'+n.dinheiro.toFixed(0)+'</td><td>'+n.vida+'%</td><td>'+Math.round(n.epsilon*100)+'%</td></tr>';});"
    " h+='<tr><td></td><td class=dim colspan=3>acham melhor</td>';"
    " votes.forEach(function(v){h+='<td class=best>'+v+'</td>';});"
    " h+='<td colspan=3></td></tr></table><div class=dim>médias em R$ por minuto de viagem; ×N = quantas viagens com aquela estratégia</div>';"
    " document.getElementById('npcs').innerHTML=h;}"
    "function tick(){fetch('/agentes').then(function(r){return r.json();}).then(draw)"
    " .catch(function(){document.getElementById('info').textContent='sem resposta do servidor';});}"
    "tick();setInterval(tick,2000);"
    "</script></body></html>";

static void serve_file(sock_t fd, const char *url) {
    char path[512];
    if (!strcmp(url, "/")) url = "/index.html";
    if (strstr(url, "..")) { http_reply(fd, "403 Forbidden", "text/plain", "403", 3); return; }
    snprintf(path, sizeof path, "%s%s", www, url);
    FILE *f = fopen(path, "rb");
    if (!f) { http_reply(fd, "404 Not Found", "text/plain", "404", 3); return; }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *body = malloc((size_t)size);
    size_t got = fread(body, 1, (size_t)size, f);
    fclose(f);
    http_reply(fd, "200 OK", content_type(path), body, got);
    free(body);
}

static void drop(int c) {
    if (clients[c].slot >= 0) {
        slot_client[clients[c].slot] = -1;
        game_disconnect(clients[c].slot);
    }
    close_sock(clients[c].fd);
    clients[c].fd = BAD_SOCK;
}

// Lê o cabeçalho HTTP. Devolve 1 se a conexão continua aberta (virou WebSocket).
static int handle_http(int c) {
    client_t *cl = &clients[c];
    cl->in[cl->in_len < IN_CAP ? cl->in_len : IN_CAP - 1] = 0;
    char *end = strstr((char *)cl->in, "\r\n\r\n");
    if (!end) return cl->in_len < IN_CAP - 1;

    char method[8] = {0}, url[256] = {0};
    sscanf((char *)cl->in, "%7s %255s", method, url);
    char *key = strstr((char *)cl->in, "Sec-WebSocket-Key:");
    if (!key) key = strstr((char *)cl->in, "sec-websocket-key:");

    if (!strcmp(url, "/status")) {
        serve_status(cl->fd);
        return 0;
    }
    if (!strcmp(url, "/agentes")) {
        serve_agents(cl->fd);
        return 0;
    }
    if (!strcmp(url, "/painel")) {
        http_reply(cl->fd, "200 OK", "text/html; charset=utf-8", PAINEL_HTML, sizeof PAINEL_HTML - 1);
        return 0;
    }
    if (strcmp(url, "/ws") != 0 || !key) {
        serve_file(cl->fd, url);
        return 0;
    }

    key += strlen("Sec-WebSocket-Key:");
    while (*key == ' ') key++;
    char accept_src[128];
    size_t klen = strcspn(key, "\r\n");
    snprintf(accept_src, sizeof accept_src, "%.*s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", (int)klen, key);
    uint8_t digest[20];
    char accept[32];
    sha1((uint8_t *)accept_src, strlen(accept_src), digest);
    base64(digest, 20, accept);
    char resp[256];
    int n = snprintf(resp, sizeof resp,
                     "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                     "Sec-WebSocket-Accept: %s\r\n\r\n",
                     accept);
    send_raw(cl->fd, resp, (size_t)n);

    cl->is_ws = 1;
    cl->in_len = 0;
    cl->slot = game_connect();
    if (cl->slot < 0) {
        const uint8_t full[] = {0x82, 3}; // S_ERROR, ERR_FULL
        ws_send(cl->fd, 0x2, full, sizeof full);
        return 0;
    }
    slot_client[cl->slot] = c;
    stats.joins++;
    printf("conexão %d entrou no slot %d\n", c, cl->slot);
    return 1;
}

// Processa os frames completos do buffer. Devolve 0 para fechar.
static int handle_ws(int c) {
    client_t *cl = &clients[c];
    for (;;) {
        if (cl->in_len < 2) return 1;
        uint8_t *b = cl->in;
        uint8_t opcode = b[0] & 0x0F;
        uint64_t len = b[1] & 0x7F;
        size_t pos = 2;
        if (len == 126) {
            if (cl->in_len < 4) return 1;
            len = (uint64_t)b[2] << 8 | b[3];
            pos = 4;
        } else if (len == 127) {
            return 0; // mensagens do jogo são pequenas
        }
        if (!(b[1] & 0x80)) return 0; // cliente sempre mascara
        if (cl->in_len < pos + 4 + len) return cl->in_len < IN_CAP;
        uint8_t *mask = b + pos, *payload = b + pos + 4;
        for (uint64_t i = 0; i < len; i++) payload[i] ^= mask[i % 4];

        if (opcode == 0x8) return 0;
        if (opcode == 0x9) ws_send(cl->fd, 0xA, payload, (size_t)len);
        if (opcode == 0x2 && cl->slot >= 0) game_receive(cl->slot, payload, (size_t)len);

        size_t used = pos + 4 + (size_t)len;
        memmove(cl->in, cl->in + used, cl->in_len - used);
        cl->in_len -= used;
    }
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc > 1) www = argv[1];
    int port = argc > 2 ? atoi(argv[2]) : 8080;
    int npcs = argc > 3 ? atoi(argv[3]) : 6;
    int per_village = argc > 4 ? atoi(argv[4]) : 6;
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#else
    signal(SIGPIPE, SIG_IGN); // jogador que caiu não pode derrubar o servidor junto
#endif
    for (int i = 0; i < MAX_CLIENTS; i++) clients[i].fd = BAD_SOCK;
    for (int i = 0; i < MAX_PLAYERS; i++) slot_client[i] = -1;

    game_init(1337, (uint32_t)time(NULL), game_send);
    printf("%d pescadores NPC no porto e %d em cada vila perto de alguém\n", game_add_npcs(npcs), per_village);
    game_village_npcs(per_village);

    sock_t srv = socket(AF_INET, SOCK_STREAM, 0);
    int yes = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof yes);
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(srv, (struct sockaddr *)&addr, sizeof addr) != 0 || listen(srv, 8) != 0) {
        fprintf(stderr, "não consegui abrir a porta %d\n", port);
        return 1;
    }
    printf("Cananeia Deep Sea: abra http://localhost:%d (cliente em %s)\n", port, www);
    fflush(stdout);

    stats.started_ms = now_ms();
    uint64_t next_tick = now_ms();
    for (;;) {
        fd_set rd;
        FD_ZERO(&rd);
        FD_SET(srv, &rd);
        sock_t maxfd = srv;
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i].fd == BAD_SOCK) continue;
            FD_SET(clients[i].fd, &rd);
            if (clients[i].fd > maxfd) maxfd = clients[i].fd;
        }
        uint64_t now = now_ms();
        uint64_t wait = next_tick > now ? next_tick - now : 0;
        struct timeval tv = {(long)(wait / 1000), (long)(wait % 1000) * 1000};
        select((int)maxfd + 1, &rd, NULL, NULL, &tv);

        if (FD_ISSET(srv, &rd)) {
            sock_t fd = accept(srv, NULL, NULL);
            int c = 0;
            while (c < MAX_CLIENTS && clients[c].fd != BAD_SOCK) c++;
            if (c == MAX_CLIENTS) {
                close_sock(fd);
            } else {
                clients[c] = (client_t){.fd = fd, .slot = -1};
            }
        }
        for (int c = 0; c < MAX_CLIENTS; c++) {
            client_t *cl = &clients[c];
            if (cl->fd == BAD_SOCK || !FD_ISSET(cl->fd, &rd)) continue;
            int n = recv(cl->fd, (char *)cl->in + cl->in_len, (int)(IN_CAP - 1 - cl->in_len), 0);
            if (n <= 0) {
                drop(c);
                continue;
            }
            cl->in_len += (size_t)n;
            int keep = cl->is_ws ? handle_ws(c) : handle_http(c);
            if (!keep) drop(c);
        }

        if (now_ms() >= next_tick) {
            if (now_ms() >= next_tick + 1000 / TICK_HZ) stats.late_ticks++; // chegou um tick atrasado
            uint64_t t0 = now_us();
            game_tick();
            uint64_t us = now_us() - t0;
            stats.tick_sum_us += us;
            stats.ticks++;
            if (us > stats.tick_max_us) stats.tick_max_us = us;
            next_tick += 1000 / TICK_HZ;
            if (now_ms() > next_tick + 1000) next_tick = now_ms(); // ficou para trás demais
        }
    }
}
